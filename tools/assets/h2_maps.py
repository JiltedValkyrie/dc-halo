#!/usr/bin/env python3
"""Every Halo 2 map the build reads, pulled from the maintainer's own disc (HALO2_XISO) into the ignored export cache export/h2/maps/.

  python tools/assets/h2_maps.py            extract what is missing (idempotent: a map already there is left alone), then convert what is missing
  python tools/assets/h2_maps.py --check    list what is missing, extract nothing (exit 1 when any)
  python tools/assets/h2_maps.py --no-convert   the extraction only
Then the two conversions the builds stage from (skipped when their output exists): the four Halo 2 arenas, convert_h2bsp.py <name>.map --out
assets_build/h2/<name> (docs/archive/multiplayer/H2B_WAR_GAMES.md "Convert"), the Mombasa gallery sky, export_h2_sky.py -> assets_build/menu/gallery_h2sky.bin, and the Halo 2 theme, extract-h2-music.py -> assets_build/menu/gallery_h2theme.dcm.
Without them a first-time builder silently gets no Halo 2 arenas and no gallery sky (build_map.stage_h2_arenas stages nothing for an unconverted map).

HALO2_XISO is an Xbox disc image (.iso/.xiso, read with tools/audio/xiso.py) or an extracted disc folder (maps/<name>, or <name> at its top).
A map also counts as present when it sits in a DCE_H2_MAPS folder (tools/assets/h2map.py find_map). A map the disc does not hold stops the run
with its name. It is run by the builder routes (launcher, build-game.ps1, make h2-map) and is not a hashed bake source; the bakes keep reading export/h2/maps through h2map.require_maps. The conversions need numpy and Pillow, the theme ffmpeg (wmav2). A product is skipped when it exists: after a change to a converter, delete that arena / sky / theme output (Recycle Bin) to make it again. An arena that takes the level cut (h2_level_cut.py) is made again when its report has no level_cut record of the cut's version. Tools only: no RAM, VRAM or audio cost."""
import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAPS = ROOT / "export" / "h2" / "maps"
ASSETS = ROOT / "assets_build"
# Every Halo 2 map a build step reads (grep 2026-11-03): the Cortana map and her scene clips (h2_cortana, h2_cortana_anims H2_SCENES), the shared and
# main-menu maps every locator points into (h2map SHARED), the Chief / gallery and sky exports (h2_chief NEEDED, export_h2_sky), and the MP arenas
# (arena_bake H2_ARENAS, mp_maps MP_H2_HOSTED). tests/test_h2_maps.py pins that a map named by those sources is in this list.
H2_MAPS = ("01b_spacestation.map", "mainmenu.map", "shared.map", "single_player_shared.map", "03a_oldmombasa.map", "05b_deltatowers.map",
           "07b_forerunnership.map", "08b_deltacontrol.map", "cyclotron.map", "lockout.map", "midship.map", "zanzibar.map",
           "ascension.map", "burial_mounds.map", "colossus.map", "foundation.map", "coagulation.map", "headlong.map", "waterworks.map", "beavercreek.map")
PACK_MAPS = ("dune.map", "warlock.map", "deltatap.map", "gemini.map", "elongation.map", "containment.map", "triplicate.map", "turf.map", "backwash.map")   # the Map Pack maps a match can host (mp_maps.MP_H2_PACK, #589): optional, only from HALO2_MMP_XISO, where the disc keeps them under demos/dlc/<pack>/
ARENAS = ("lockout", "zanzibar", "midship", "cyclotron", "ascension", "burial_mounds", "colossus", "foundation", "coagulation", "headlong", "waterworks", "h2_beavercreek")   # #594 adds the last four (match maps only; h2_beavercreek reads beavercreek.map, h2map.FILE_ALIAS); the first four are arena_bake.H2_ARENAS (FIREFIGHT), the last four match maps only (#541): plain levels; the arenas in mp_maps.MP_H2_OBJECTS (Midship, #499) are converted with --objects too (the FIREFIGHT H2_OBJECTS=1 variant stays opt-in)
SKY_NAME = "gallery_h2sky.bin"
THEME_NAME = "gallery_h2theme.dcm"   # tools/extract-h2-music.py: the Halo 2 main menu theme out of mainmenu.map (decoded with ffmpeg)
CHUNK = 1 << 22


def _folders(dest):
    return [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [Path(dest)]


def present(name, dest=MAPS):
    return any((d / name).is_file() and (d / name).stat().st_size > 0 for d in _folders(dest))


def _from_folder(disc, name):
    return next((p for p in (disc / "maps" / name, disc / name) if p.is_file() and p.stat().st_size > 0), None)


def ensure(source=None, dest=MAPS, names=H2_MAPS):
    """Extract every map of `names` that is not in `dest` (or a DCE_H2_MAPS folder). Returns (already_there, extracted, missing_on_disc).
    SystemExit when HALO2_XISO is needed and unusable."""
    dest = Path(dest)
    todo = [n for n in names if not present(n, dest)]
    there = [n for n in names if n not in todo]
    if not todo:
        return there, [], []
    raw = source if source is not None else os.environ.get("HALO2_XISO", "")
    if not raw:
        raise SystemExit("HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; the build needs these Halo 2 maps: " + ", ".join(todo))
    disc = Path(raw).expanduser()
    if not disc.exists():
        raise SystemExit("HALO2_XISO does not name a readable Halo 2 Xbox XISO or extracted disc folder.")
    dest.mkdir(parents=True, exist_ok=True)
    done, missing = [], []
    iso = None
    if not disc.is_dir():
        sys.path.insert(0, str(ROOT / "tools" / "audio"))
        import xiso
        iso = xiso.XIso(disc)
    for name in todo:
        if iso is None:
            src = _from_folder(disc, name)
            if src is None:
                missing.append(name)
                continue
            _copy(name, dest, src=src)
        else:
            try:
                _copy(name, dest, iso=iso, where=iso.find(f"maps/{name}"))
            except FileNotFoundError:
                missing.append(name)
                continue
        done.append(name)
    return there, done, missing


def _copy(name, dest, src=None, iso=None, where=None):
    """dest/<name> from the file `src`, or from the disc image `iso` at `where` = (start, length)."""
    out = dest / name
    part = dest / (name + ".part")
    if iso is None:
        shutil.copyfile(src, part)
    else:
        start, length = where
        with open(part, "wb") as f:
            left, at = length, 0
            while left:
                n = min(CHUNK, left)
                chunk = iso._read(start, n, at)   # one find per map, then plain sector reads
                if len(chunk) != n:
                    f.close()
                    part.unlink()
                    raise SystemExit(f"{name}: the disc image ends early (read {at + len(chunk)} of {length} bytes). Use an intact Halo 2 disc image.")
                f.write(chunk)
                at += n
                left -= n
    part.replace(out)   # only a whole file is ever named <map>: a stopped run leaves a .part, never a short map


def _config_value(key):
    """`key` from config/config.local, or "" (the environment is read first by the caller)."""
    p = ROOT / "config" / "config.local"
    if p.is_file():
        for line in p.read_text().splitlines():
            if line.startswith(key + "="):
                return line.split("=", 1)[1].strip()
    return ""


def ensure_pack(source=None, dest=MAPS, names=PACK_MAPS):
    """The Map Pack maps (#589): extract every map of `names` that is not there yet from HALO2_MMP_XISO, the builder's own Map Pack disc image
    (.iso/.xiso, maps under demos/dlc/<pack>/) or an extracted folder (any depth). Optional: no key installs nothing and stops nothing.
    Returns (already_there, extracted, missing_on_disc)."""
    dest = Path(dest)
    todo = [n for n in names if not present(n, dest)]
    there = [n for n in names if n not in todo]
    raw = source if source is not None else os.environ.get("HALO2_MMP_XISO", "") or _config_value("HALO2_MMP_XISO")
    if not todo or not raw:
        return there, [], []
    disc = Path(raw).expanduser()
    if not disc.exists():
        raise SystemExit("HALO2_MMP_XISO does not name a readable Halo 2 Map Pack disc image or extracted folder.")
    dest.mkdir(parents=True, exist_ok=True)
    if disc.is_dir():
        found = {p.name: p for p in disc.rglob("*.map") if p.name in todo}
    else:
        sys.path.insert(0, str(ROOT / "tools" / "audio"))
        import xiso
        iso = xiso.XIso(disc)
        found = {Path(path).name: path for path, _size, _sector, is_dir in iso.walk() if not is_dir and Path(path).name in todo}
    done = []
    for name in todo:
        if name not in found:
            continue
        if disc.is_dir():
            _copy(name, dest, src=found[name])
        else:
            _copy(name, dest, iso=iso, where=iso.find(found[name]))
        done.append(name)
    return there, done, [n for n in todo if n not in done]


def uncut(name, report, cut):
    """True when arena `name` takes the level cut (h2_level_cut.applies) and its <name>.h2b.json has no level_cut record of the cut's VERSION: converted again."""
    if (name not in ARENAS and name + ".map" not in PACK_MAPS) or not cut.applies(name):
        return False
    try:
        rec = json.loads(Path(report).read_text()).get("level_cut")
    except (OSError, ValueError):
        return True
    weld = {k: v for k, v in (rec or {}).get("weld", {}).items() if k != "vertices"} or None   # the setting, not its counts
    return not rec or rec.get("version") != cut.VERSION or weld != cut.weld_record(name)


def old_convert(report, version):
    """True when an arena's <name>.h2b.json was written by another convert_h2bsp.CONVERT_VERSION (or none): converted again."""
    try:
        return json.loads(Path(report).read_text()).get("convert_version") != version
    except (OSError, ValueError):
        return True


def objects_current(product, name, cut):
    """True when the arena's objects variant exists and carries the current prop cut."""
    dcb = product.parent / f"{name}.objects.dcb"
    return dcb.is_file() and not props_uncut(product, cut)


def props_uncut(report, cut):
    """True when an objects arena's <name>.h2b.json has no with_objects.prop_cut record of h2_level_cut.PROP_VERSION: converted again."""
    try:
        rec = (json.loads(Path(report).read_text()).get("with_objects") or {}).get("prop_cut")
    except (OSError, ValueError):
        return True
    return not rec or rec.get("version") != cut.PROP_VERSION


def convert(assets=ASSETS, maps=MAPS, run=subprocess.run):
    """The conversions the disc stages read, each skipped when its output is there: assets/h2/<arena>/<arena>.h2b.json (the converter's last file) for the four arenas and
    assets/menu/gallery_h2sky.bin and assets/menu/gallery_h2theme.dcm. The maps are found through DCE_H2_MAPS (h2map.find_map). Returns the names made; SystemExit naming the step that failed."""
    assets = Path(assets)
    env = dict(os.environ, DCE_H2_MAPS=os.pathsep.join([p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [str(maps)]))   # h2map.MAP_DIRS order
    tools = ROOT / "tools" / "assets"
    sys.path.insert(0, str(tools))
    import mp_maps
    jobs = [(name, assets / "h2" / name / f"{name}.h2b.json",   # convert_h2bsp.py writes the report last: a run that died after the .dcb is converted again
             [sys.executable, str(tools / "convert_h2bsp.py"), f"{name}.map", "--out", str(assets / "h2" / name)] + (["--objects"] if name in mp_maps.MP_H2_OBJECTS else []))
            for name in ARENAS + tuple(n[:-4] for n in PACK_MAPS if present(n, maps))]   # a Map Pack map only when it was extracted (#589)
    jobs.append(("gallery sky", assets / "menu" / SKY_NAME, [sys.executable, str(tools / "export_h2_sky.py"), "--output", str(assets / "menu")]))
    jobs.append(("gallery theme", assets / "menu" / THEME_NAME, [sys.executable, str(ROOT / "tools" / "extract-h2-music.py"), "--output", str(assets / "menu")]))
    import h2_level_cut
    import convert_h2bsp
    import h2_card_cut
    made = []
    for name, product, argv in jobs:
        arena = product.name.endswith(".h2b.json")
        objects_ok = "--objects" not in argv or objects_current(product, name, h2_level_cut)
        current = product.is_file() and objects_ok and not uncut(name, product, h2_level_cut)
        if current and not (arena and old_convert(product, convert_h2bsp.CONVERT_VERSION)):
            h2_card_cut.ensure(product.parent, name)   # foliage cards dropped or thinned (h2_card_cut.CUTS)
            continue
        print(f"Halo 2 conversion: {name} ...", flush=True)
        result = run(argv, env=env)
        if result.returncode or not product.is_file():
            raise SystemExit(f"Halo 2 conversion of {name} failed (exit {result.returncode}); expected {product.name}; the lines above say why")
        h2_card_cut.ensure(product.parent, name)
        made.append(name)
    return made


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="list what is missing, extract nothing")
    ap.add_argument("--no-convert", action="store_true", help="extract only; skip the arena and gallery sky conversions")
    ns = ap.parse_args(argv)
    if ns.check:
        missing = [n for n in H2_MAPS if not present(n)]
        print("Halo 2 maps missing: " + (", ".join(missing) if missing else "none"))
        return 1 if missing else 0
    there, done, missing = ensure()
    print(f"Halo 2 maps: {len(there)} already in export/h2/maps, {len(done)} extracted" + (": " + ", ".join(done) if done else ""))
    if missing:
        print("Your Halo 2 disc does not hold: " + ", ".join(missing) + ". Use the other Halo 2 disc image or an extracted disc that has maps/<name>.", file=sys.stderr)
        return 1
    there, done, missing = ensure_pack()
    if there or done or missing:
        print(f"Halo 2 Map Pack maps: {len(there)} already there, {len(done)} extracted" + (": " + ", ".join(done) if done else "")
              + ("; your Map Pack disc does not hold: " + ", ".join(missing) + " (those maps are left out)" if missing else ""))
    if not ns.no_convert:
        made = convert()
        print("Halo 2 conversions: " + (", ".join(made) + " made" if made else "all already there"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
