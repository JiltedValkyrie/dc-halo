#!/usr/bin/env python3
"""Every Halo 2 map the build reads, pulled from the user's own disc (HALO2_XISO) into the ignored export cache export/h2/maps/.

  python tools/assets/h2_maps.py            extract what is missing (idempotent: a map already there is left alone)
  python tools/assets/h2_maps.py --check    list what is missing, extract nothing (exit 1 when any)

HALO2_XISO is an Xbox disc image (.iso/.xiso, read with tools/audio/xiso.py) or an extracted disc folder (maps/<name>, or <name> at its top).
A map also counts as present when it sits in a DCE_H2_MAPS folder (tools/assets/h2map.py find_map). A map the disc does not hold stops the run
with its name. This file is new and read by no bake step; the bakes keep reading export/h2/maps through h2map.require_maps. Tools only: no RAM, VRAM or audio cost."""
import argparse
import os
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAPS = ROOT / "export" / "h2" / "maps"
# Every Halo 2 map a build step reads (grep 2026-11-03): the Cortana map and her scene clips (h2_cortana, h2_cortana_anims H2_SCENES), the shared and
# main-menu maps every locator points into (h2map SHARED), the Chief / gallery and sky exports (h2_chief NEEDED, export_h2_sky), and the MP arenas
# (arena_bake H2_ARENAS, mp_maps MP_H2_HOSTED). tests/test_h2_maps.py pins that a map named by those sources is in this list.
H2_MAPS = ("01b_spacestation.map", "mainmenu.map", "shared.map", "single_player_shared.map", "03a_oldmombasa.map", "05b_deltatowers.map",
           "07b_forerunnership.map", "08b_deltacontrol.map", "cyclotron.map", "lockout.map", "midship.map", "zanzibar.map")
CHUNK = 1 << 22


def _folders(dest):
    return [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [Path(dest)]


def present(name, dest=MAPS):
    return any((d / name).is_file() for d in _folders(dest))


def _from_folder(disc, name):
    return next((p for p in (disc / "maps" / name, disc / name) if p.is_file()), None)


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
        out = dest / name
        part = dest / (name + ".part")
        if iso is None:
            src = _from_folder(disc, name)
            if src is None:
                missing.append(name)
                continue
            shutil.copyfile(src, part)
        else:
            try:
                start, length = iso.find(f"maps/{name}")
            except FileNotFoundError:
                missing.append(name)
                continue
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
        done.append(name)
    return there, done, missing


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="list what is missing, extract nothing")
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
    return 0


if __name__ == "__main__":
    sys.exit(main())
