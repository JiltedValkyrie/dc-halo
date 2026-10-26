"""tools/assets/stage_h2_arena.py (H2b P5): the Halo 2 arena's files into a host folder: bitmaps.pak merge, biped physics splice, tag id guard. The pak and splice
tests are synthetic; the end to end one skips without her lockout.map (export/h2/maps or DCE_H2_MAPS)."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_features as cf  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402
import convert_h2bsp as c2  # noqa: E402
import h2bsp  # noqa: E402
import stage_h2_arena as st  # noqa: E402

LOCKOUT = h2bsp.h2map.find_map("lockout.map")


def fake_pak(tags, fill):
    rows, blobs = [], bytearray()
    for i, t in enumerate(tags):
        while len(blobs) % 32:
            blobs.append(0)
        blob = bytes([fill + i]) * (40 + 8 * i)
        rows.append((t, 0, len(blobs), len(blob), 64, 64, 64, 0, 1, 7, 3))
        blobs += blob
    return bytes(cbm.pack_pak(rows, bytes(blobs))), [bytes([fill + i]) * (40 + 8 * i) for i in range(len(tags))]


class Merge(unittest.TestCase):
    def test_host_bytes_survive_and_new_entries_follow(self):
        host, hb = fake_pak([3, 9, 11], 10)
        new, nb = fake_pak([50000, 50001], 100)
        out = st.merge_bitmaps(host, new)
        rows = st.read_pak(out)
        self.assertEqual([r[0] for r in rows], [3, 9, 11, 50000, 50001])
        for r, blob in zip(rows, hb + nb):
            self.assertEqual(out[r[1]:r[1] + r[2]], blob)
        self.assertTrue(all(r[1] % 32 == 0 for r in rows))
        self.assertEqual(rows[0][3:], st.read_pak(host)[0][3:])   # sizes, format, flags untouched

    def test_a_clash_is_refused(self):
        host, _ = fake_pak([3, 50000], 10)
        new, _ = fake_pak([50000], 100)
        with self.assertRaises(ValueError):
            st.merge_bitmaps(host, new)

    def test_every_arena_has_its_own_tag_block(self):
        """All four arenas are merged into the same host pak: each needs its own id block (one default for all made every map after the first a clash)."""
        import arena_bake
        self.assertEqual(set(c2.TAG_BASES), set(arena_bake.H2_ARENAS))
        bases = sorted(c2.TAG_BASES.values())
        self.assertTrue(all(b - a >= 1000 for a, b in zip(bases, bases[1:])))
        self.assertLess(bases[-1] + 1000, 65536)


@unittest.skipUnless(LOCKOUT, "no lockout.map")
class Lockout(unittest.TestCase):
    def test_stage_into_a_host(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            src, host = tmp / "h2", tmp / "ffc40"
            c2.main(["lockout.map", "--out", str(src)])
            (host / "bsp").mkdir(parents=True)
            hpak, hb = fake_pak([1, 2, 3], 10)
            (host / "bitmaps.pak").write_bytes(hpak)
            (host / "tagindex.bin").write_bytes(b"DCTI" + struct.pack("<I", 3000) + bytes(16))
            phys = bytes(range(64)) * 2
            (host / "bsp" / "c40_a.dcm").write_bytes(st.splice_phys((src / "lockout.dcm").read_bytes(), phys))
            out = st.stage(src, host, "lockout")
            self.assertEqual(set(out), {"lockout.dcb", "lockout.dco", "lockout.dcn", "lockout.dcc", "lockout.dcm", "bitmaps.pak"})
            d = cf.Dcm((host / "bsp" / "lockout.dcm").read_bytes())
            self.assertEqual(d.data[d.h["off_phys"]:d.h["off_phys"] + d.h["phys_bytes"]], phys)   # the host's rows ride along
            self.assertEqual(d.nl, cf.Dcm((src / "lockout.dcm").read_bytes()).nl)                # and the leaves are the converter's
            pak = (host / "bitmaps.pak").read_bytes()
            rows = st.read_pak(pak)
            self.assertEqual(len(rows), 3 + len(st.read_pak((src / "lockout.h2bm").read_bytes())))
            for r, blob in zip(rows[:3], hb):
                self.assertEqual(pak[r[1]:r[1] + r[2]], blob)
            # the BSP's materials name tags the merged pak holds
            import struct as s
            dcb = (host / "bsp" / "lockout.dcb").read_bytes()
            nm = s.unpack_from("<I", dcb, 8)[0]
            moff = s.unpack_from("<I", dcb, 64)[0]
            ids = {r[0] for r in rows}
            for i in range(nm):
                base = s.unpack_from("<I", dcb, moff + 16 * i + 8)[0]
                self.assertTrue(base == 0xFFFFFFFF or base in ids)
            with self.assertRaises(FileExistsError):
                st.stage(src, host, "lockout")
            st.stage(src, host, "lockout", force=True)                                            # a re-stage keeps the pak as it is
            self.assertEqual((host / "bitmaps.pak").read_bytes(), pak)

    def test_the_objects_variant_is_staged_on_request_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            src = tmp / "h2"
            c2.main(["lockout.map", "--out", str(src), "--objects"])
            self.assertTrue((src / "lockout.objects.dcb").exists() and (src / "lockout.dcb").exists())
            self.assertGreater((src / "lockout.objects.dcb").stat().st_size, (src / "lockout.dcb").stat().st_size)   # the crates and scenery
            for objects in (False, True):
                host = tmp / ("with" if objects else "plain")
                (host / "bsp").mkdir(parents=True)
                (host / "bitmaps.pak").write_bytes(fake_pak([1, 2, 3], 10)[0])
                (host / "tagindex.bin").write_bytes(b"DCTI" + struct.pack("<I", 3000) + bytes(16))
                (host / "bsp" / "c40_a.dcm").write_bytes(st.splice_phys((src / "lockout.dcm").read_bytes(), bytes(range(64))))
                st.stage(src, host, "lockout", objects=objects)
                stem = "lockout.objects" if objects else "lockout"
                self.assertEqual((host / "bsp" / "lockout.dcb").read_bytes(), (src / f"{stem}.dcb").read_bytes())
                self.assertEqual((host / "bsp" / "lockout.dco").read_bytes(), (src / f"{stem}.dco").read_bytes())
                self.assertEqual(len(st.read_pak((host / "bitmaps.pak").read_bytes())), 3 + len(st.read_pak((src / f"{stem}.h2bm").read_bytes())))
                self.assertEqual((host / "bsp" / "lockout.dcc").read_bytes(), (src / f"{stem}.dcc").read_bytes())   # the variant brings its own collision (the objects' solids)
            self.assertNotEqual((src / "lockout.objects.dcc").read_bytes(), (src / "lockout.dcc").read_bytes())
            (src / "lockout.objects.dcb").unlink()
            host = tmp / "again"
            (host / "bsp").mkdir(parents=True)
            (host / "bitmaps.pak").write_bytes(fake_pak([1], 1)[0])
            (host / "bsp" / "c40_a.dcm").write_bytes(st.splice_phys((src / "lockout.dcm").read_bytes(), bytes(range(64))))
            with self.assertRaises(FileNotFoundError):   # asked for, not converted: nothing is written
                st.stage(src, host, "lockout", objects=True)
            self.assertFalse((host / "bsp" / "lockout.dcb").exists())

    def test_low_tag_ids_are_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            src, host = tmp / "h2", tmp / "c40"
            c2.main(["lockout.map", "--out", str(src), "--tag-base", "100"])
            (host / "bsp").mkdir(parents=True)
            (host / "bitmaps.pak").write_bytes(fake_pak([1], 1)[0])
            (host / "tagindex.bin").write_bytes(b"DCTI" + struct.pack("<I", 3000) + bytes(16))
            (host / "bsp" / "x.dcm").write_bytes(st.splice_phys((src / "lockout.dcm").read_bytes(), bytes(16)))
            with self.assertRaises(ValueError):
                st.stage(src, host, "lockout")


if __name__ == "__main__":
    unittest.main()
