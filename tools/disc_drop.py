"""The GD-ROM disc split without the three DISCOGRAPHY stream songs (2026-12-04, replaces "move three songs to disc 1").

  python tools/disc_drop.py [SRC [DEST]]   the release split of tools/stage_discs.py, minus GDROM_DROP (the launcher's gdrom branch runs this)
  python tools/disc_drop.py --sizes [SRC]  the sector counts of the discs without them

Every other argument is stage_discs.main's. The three songs (HOLD THE DOOR, THE WELD GIVES WAY, No God Amongst Men: 12,788 + 13,180 + 12,165 = 38,133 sectors,
74.5 MiB, all disc 2) are the DISCOGRAPHY's own copies; the fights play the ffmusic/ copies that stay on both discs, and every reader probes the file (audio.c
tracks[], main.c dg_present: the track is hidden). The single image (Emulator, GDemu, build) is not split, so it keeps all three at full quality. Her OUTPOST
opening and end theme stay on both discs.

Why a wrapper and not an edit of stage_discs.py: that file is in every map's bake fingerprint (tools/assets/bake_reuse.py script_closure, through the string
literal in verify_build_inputs.py), so one byte of it rebakes all maps. Nothing baked changes here: no profile_record.json key, no rebake; a staged disc is
never overwritten, so a disc staged before this must be recycled first. This file is named by no bake script, so it is outside the fingerprint."""
import contextlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import stage_discs  # noqa: E402

GDROM_DROP = ("dce_outpost_covenant.dcm", "dce_outpost_flood.dcm", "dce_no_god_amongst_men.dcm")


@contextlib.contextmanager
def applied():
    """stage_discs.root_on_disc answers False for GDROM_DROP while inside (stage(), plan(), size_report() and --sizes all ask it), the old answer after."""
    original = stage_discs.root_on_disc
    stage_discs.root_on_disc = lambda name, disc, src=None: name not in GDROM_DROP and original(name, disc, src)
    try:
        yield
    finally:
        stage_discs.root_on_disc = original


def main(argv):
    with applied():
        return stage_discs.main(argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
