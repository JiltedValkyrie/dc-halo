"""FF-NET S0 (Lead 2026-12-04): release disc 3 plus FIREFIGHT's ffc40 host copy, for a PARITYTEST gdrom MP image built with MP_FF=1 (mk/mp.mk).

  python tools/disc3_ff.py [DEST]   stage_discs.py --mp-stage DEST --release, then DEST/ffc40 (default DEST assets_build/discs/disc3)

The MP ELF's FIREFIGHT (src/level.c ff_hosts under DCE_MP_FF) finds every side on /cd/ffc40 on disc 3, which has no c40, d40 or b30. The copy is the one disc 1 gets
(build_map.stage_firefight_host from assets_build/c40, with FIREFIGHT_FLOOD_BSPS): 76 files, about 31,771 sectors (disc 3 335,546 -> about 367,317, under the 392,850
release line). No ffmaw (+26,240 sectors would pass the line). tools/build-game.ps1 runs this instead of stage_discs.py only for -MpRelease with MP_FF=1 and a PARITYTEST
image name; a release disc 3 never gets it.

Why a wrapper and not an edit of stage_discs.py: that file is in every map's bake fingerprint (tools/disc_drop.py says why); nothing baked changes here. This file is
named by no bake script, so it is outside the fingerprint."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
import stage_discs  # noqa: E402
import build_map  # noqa: E402


def add_ffc40(dest, src=None):
    """DEST/ffc40 from src (assets_build/c40 by default). -> bytes staged; SystemExit when c40 is not built (S0 has no host without it)."""
    src = Path(src) if src else ROOT / "assets_build" / build_map.FIREFIGHT_FLOOD_HOST
    n = build_map.stage_firefight_host(dest, src, build_map.FIREFIGHT_FLOOD_HOST, build_map.FIREFIGHT_FLOOD_FOLDER, build_map.FIREFIGHT_FLOOD_BSPS)
    if not n:
        sys.exit(f"disc3_ff: {src} has no models.pak: python tools/assets/build_map.py --map {build_map.FIREFIGHT_FLOOD_HOST} first")
    return n


def main(argv):
    dest = Path(argv[0]) if argv else ROOT / "assets_build" / "discs" / "disc3"
    code = stage_discs.main(["--mp-stage", str(dest), "--release"])
    if code:
        return code
    n = add_ffc40(dest)
    files = [p for p in (dest / build_map.FIREFIGHT_FLOOD_FOLDER).rglob("*") if p.is_file()]
    print(f"disc3_ff: {dest}: + /{build_map.FIREFIGHT_FLOOD_FOLDER} {len(files)} files, {n / 1048576:.1f} MiB, "
          f"{sum(-(-p.stat().st_size // 2048) for p in files)} sectors (FF-NET S0, PARITYTEST only)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
