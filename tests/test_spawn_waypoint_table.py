"""CAMPAIGN_VERSION 7 (Fix B, 2026-10-22): a spawn row is 60 bytes on disc and in the heap (src/campaign.h campaign_spawn_t), its waypoints live in a table after the
groups (header reserved[1] = the points). convert_campaign.pack_package packs the converter's SPAWN_ROW rows, read_package gives them back as the same tuples: the
waypoints survive the table. The C loader side is tests/campaign_test.c test_spawn_waypoint_table."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc   # noqa: E402

MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def spawn(sid, waypoints, flags=0):
    flat = [x for point in waypoints for x in point] + [0.0] * (24 - 3 * len(waypoints))
    return struct.pack(cc.SPAWN_ROW, sid, 0, sid, 0xFFFFFFFF, 208, 207, 0, 2, 2, 1.0 + sid, 2.0, 3.0, 0.5, len(waypoints), *flat, flags)


class SpawnWaypointTable(unittest.TestCase):
    def package(self, spawns):
        name = lambda text: text.encode().ljust(32, b"\0")   # noqa: E731
        parts = [[], [], [struct.pack("<32s5fI", name("__start_0"), 0, 0, 0, 0, 0, 0)], spawns, [], [struct.pack("<3I32s", 0, 1, 0, name("t"))],
                 [struct.pack("<4If", cc.OPS["end"], 0, 0, 0, 0)], [], [struct.pack("<f", 0)] * 128]
        return cc.pack_package(parts, [], 0)

    def test_the_rows_are_60_bytes_and_the_waypoints_come_back(self):
        self.assertEqual((struct.calcsize(cc.SPAWN_PACKED), struct.calcsize(cc.SPAWN_ROW), cc.VERSION), (60, 156, 7))
        rows = [spawn(0, [(1.0, 2.0, 3.0), (4.0, 5.0, 6.0)]), spawn(1, [], cc.SPAWN_FLAG_DISABLED), spawn(2, [(-7.5, 8.25, 0.5)] * 8)]
        blob = self.package(rows)
        header = struct.unpack_from(cc.HEADER, blob)
        self.assertEqual((header[1], header[7], header[15]), (7, 3, 10))   # version, spawn rows, waypoint points
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "t.dccp"
            path.write_bytes(blob)
            back = cc.read_package(path)
        self.assertEqual(back["spawns"], [struct.unpack(cc.SPAWN_ROW, r) for r in rows])
        self.assertEqual(back["version"], 7)

    def test_more_than_eight_waypoints_are_refused(self):
        row = bytearray(spawn(0, []))
        struct.pack_into("<I", row, 52, 9)
        with self.assertRaises(ValueError):
            self.package([bytes(row)])

    def test_built_packages_are_version_7_and_their_tables_hold_every_waypoint(self):
        seen = 0
        for name in MAPS:
            path = ROOT / f"assets_build/{name}/campaign/{name}.dccp"
            if not path.is_file():
                continue
            data = path.read_bytes()
            header = struct.unpack_from(cc.HEADER, data)
            if header[1] != 7:
                self.skipTest(f"{name}.dccp is version {header[1]}: rebuild the packages (convert_campaign.py)")
            seen += 1
            rows = [struct.unpack_from(cc.SPAWN_PACKED, data, 64 + sum(header[4 + i] * struct.calcsize(f) for i, f in enumerate(cc.SECTION_ROWS[:3])) + 60 * i)
                    for i in range(header[7])]
            self.assertEqual(sum(r[14] for r in rows), header[15], name)   # the table holds exactly the rows' waypoints, in row order
            self.assertTrue(all(r[14] <= 8 and (r[14] == 0 or r[13] + r[14] <= header[15]) for r in rows), name)
        if not seen:
            self.skipTest("no built package")


if __name__ == "__main__":
    unittest.main()
