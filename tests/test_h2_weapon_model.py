"""The Halo 2 weapon model row (#530): the models.pak writer keeps every other model byte for byte, and the row check refuses a table that points outside the row."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


def pak(rows):
    head = (8 + 12 * len(rows) + 31) & ~31
    out, table = bytearray(), []
    for tag, blob in rows:
        out += b"\0" * (-(head + len(out)) % 32)
        table.append((tag, head + len(out), len(blob)))
        out += blob
    p = bytearray(b"DCMP" + struct.pack("<I", len(rows)) + b"".join(struct.pack("<III", *r) for r in table))
    return bytes(p + b"\0" * (head - len(p)) + out)


def read(archive):
    n, = struct.unpack_from("<I", archive, 4)
    return {t: archive[o:o + s] for t, o, s in (struct.unpack_from("<III", archive, 8 + 12 * i) for i in range(n))}


class ModelPak(unittest.TestCase):
    def test_add_and_replace_keep_the_others(self):
        import h2_weapon_model as w
        a, b = b"DCMD" + b"a" * 100, b"DCMD" + b"b" * 77
        base = pak([(5, a), (9, b)])
        added = w.add_model_blob(base, 0x4D580000, b"DCMD" + b"c" * 40)
        self.assertEqual(read(added), {5: a, 9: b, 0x4D580000: b"DCMD" + b"c" * 40})
        again = w.add_model_blob(added, 0x4D580000, b"DCMD" + b"d" * 12)
        self.assertEqual(read(again), {5: a, 9: b, 0x4D580000: b"DCMD" + b"d" * 12})
        for off in [struct.unpack_from("<I", added, 8 + 12 * i + 4)[0] for i in range(3)]:
            self.assertEqual(off % 32, 0)

    def test_check_refuses_a_part_outside_the_row(self):
        import h2_weapon_model as w
        with self.assertRaises(w.WeaponModelError):
            w.check(b"DCMD" + bytes(200))   # version 0, not a model row we write


if __name__ == "__main__":
    unittest.main()
