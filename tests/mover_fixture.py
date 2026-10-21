"""Synthetic OpenCE-mover files for tests that stage fake maps (K2-C3).

`tools/assets/mover_files.py require` makes a missing or stale bsp/<name>.dcm a hard staging failure, so a test that builds a fake assets_build tree and stages it
(tests/test_campaign_staging.py, test_cutscene_baking.py, test_vehicle_draw.py) writes a .dcc / .dcm pair that passes the same checks the game's amove_load makes:
the DCCB head with a node and plane count, a DCMF v2 header that repeats them and the right file size, and a phys section of the exact size read_rows demands.
The tables behind the headers are not read by the staging check, so they are zeros."""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_features as cf  # noqa: E402


def synthetic_dcc(directory, name, nodes=40, planes=30):
    path = Path(directory) / f"{name}.dcc"
    path.write_bytes(b"DCCB" + struct.pack("<III", 3, nodes, planes) + bytes(64))
    return path


def synthetic_dcm(path, nodes=40, planes=30, rows=2, row_size=cf.BIPED_ROW_SIZE, variants=3, phys_extra=0, trim=0):
    """A .dcm whose header and phys section pass amove_load's checks."""
    phys = struct.pack("<4I", rows, row_size, 7, variants) + bytes(cf.PHYS_PLAYER_BYTES) + bytes(rows * row_size) + bytes(variants * 8) + bytes(phys_extra)
    head = cf.HEADER_SIZE
    words = dict.fromkeys(cf.H, 0)
    words.update(version=cf.VERSION, dcc_nodes=nodes, dcc_planes=planes, off_phys=head, phys_bytes=len(phys), file_size=head + len(phys) - trim)
    data = cf.MAGIC + struct.pack(f"<{cf.HEADER_WORDS}I", *[words[k] for k in cf.H]) + phys
    Path(path).write_bytes(data[:len(data) - trim])


def write_pair(bsp_dir, *names):
    """A valid .dcc + .dcm for each name in bsp_dir (created)."""
    Path(bsp_dir).mkdir(parents=True, exist_ok=True)
    for name in names or ("fixture",):
        synthetic_dcm(synthetic_dcc(bsp_dir, name).with_suffix(".dcm"))
