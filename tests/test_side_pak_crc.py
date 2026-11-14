"""#332 (her b6 boot: the Jackal / Flood / enemy LODs and the under-24 px meshes were not seen): every row of a DCMT side pak (models_a / models_b / models_f / models_x.pak) carries the
crc32 of the models.pak blob it was cut from, and the runtime takes the row only when that crc is the loaded blob's (src/model_tier.h model_sxfar_row: MODEL_SXFAR_STALE, the character tier
rows the same). A models.pak rewritten after the side paks (a later step, a partial rebake) makes the rows read as none, with no error: the LODs silently vanish. Her b6 had models.pak
newer than models_x.pak by 20 minutes (the file times alone prove nothing: the crc is of the content). This reads the built maps under assets_build (skips when there are none) and fails on
any row whose crc is not its tag's blob, any row whose tag is not in models.pak, and any DCMT table that does not parse."""
import struct
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
SIDE = ("models_a.pak", "models_b.pak", "models_f.pak", "models_x.pak")


def blob_crcs(path):
    data = path.read_bytes()
    assert data[:4] == b"DCMP", path
    count, = struct.unpack_from("<I", data, 4)
    out = {}
    for i in range(count):
        tag, off, size = struct.unpack_from("<III", data, 8 + 12 * i)
        out[tag] = zlib.crc32(data[off:off + size])
    return out


def side_rows(path):
    data = path.read_bytes()
    if data[:4] != b"DCMT":
        return None
    count, = struct.unpack_from("<I", data, 4)
    return [struct.unpack_from("<IIII", data, 8 + 16 * i) for i in range(count)]


class SidePakCrc(unittest.TestCase):
    def test_every_row_matches_its_models_pak_blob(self):
        folders = sorted({p.parent for p in BUILD.glob("*/models.pak")} | {p.parent for p in BUILD.glob("*/*/models.pak")})
        if not folders:
            self.skipTest("no built maps under assets_build")
        checked = 0
        for folder in folders:
            crcs = blob_crcs(folder / "models.pak")
            for name in SIDE:
                path = folder / name
                if not path.exists():
                    continue
                rows = side_rows(path)
                with self.subTest(map=folder.name, pak=name):
                    self.assertIsNotNone(rows, "not a DCMT pak")
                    stale = [t for t, _o, _s, c in rows if t in crcs and c != crcs[t]]
                    absent = [t for t, _o, _s, _c in rows if t not in crcs]
                    self.assertEqual([], stale, f"rows cut from an older models.pak blob (rebake models): tags {stale}")
                    self.assertEqual([], absent, f"rows for tags models.pak does not hold: {absent}")
                    checked += len(rows)
        self.assertGreater(checked, 0)


if __name__ == "__main__":
    unittest.main()
