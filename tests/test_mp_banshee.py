"""MULTIPLAYER: the Banshee of the Containment arena (tools/assets/mp_banshee.py, F-MMP-BANSHEE). Pure functions only: nothing is written.

The tests read the built files of the campaign map b30 and of bloodgulch (assets_build). Without them (a fresh checkout) every test skips.
The built bloodgulch tag index and bitmap file already hold the rows the step imported, so the tests drop those rows first, as the step does
before each run."""
import json
import os
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# a scratch tree reads the shared staging
ASSETS = Path(os.environ.get("DCE_ASSETS_BUILD", ROOT / "assets_build"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))

HAVE = all((ASSETS / m / f).is_file() for m, f in (("b30", "tagindex.bin"), ("b30", "weapons.bin"), ("bloodgulch", "tagindex.bin"),
                                                  ("bloodgulch", "weapons.bin"), ("bloodgulch", "vehicles.bin"), ("bloodgulch", "vehcoll.pak")))
NONE = 0xFFFFFFFF


def host_without_imports(cust, host_dir):
    """-> (tag index rows, bitmap rows) of the host as it was before the step imported any vehicle: the rows the step's own list names are cut."""
    rows = cust.read_tagindex((host_dir / "tagindex.bin").read_bytes())
    bitmaps = cust.read_bitmaps((host_dir / "bitmaps.pak").read_bytes())
    side = host_dir / "vehicle_imports.json"
    if not side.is_file():
        return rows, bitmaps
    prev = json.loads(side.read_text(encoding="utf-8"))
    if prev.get("undone") or not prev.get("tags_added"):
        return rows, bitmaps
    first = min(int(t) for t, _c, _n in prev["tags_added"])
    drop = set(prev.get("bitmaps", []))
    return rows[:first], [r for r in bitmaps if r[0] not in drop]


@unittest.skipUnless(HAVE, "assets_build/b30 or assets_build/bloodgulch is not built")
class BansheeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import mp_banshee as mb
        import custom_models as cust
        import export_vehicles as ev
        cls.mb, cls.cust, cls.ev = mb, cust, ev
        cls.donor = mb.load_donor(ASSETS / "b30")
        cls.host_ti, host_bitmap_rows = host_without_imports(cust, ASSETS / "bloodgulch")
        cls.host_vehicles = ev.unpack((ASSETS / "bloodgulch" / "vehicles.bin").read_bytes())
        cls.host_weapons = (ASSETS / "bloodgulch" / "weapons.bin").read_bytes()
        cls.host_bitmaps = mb.bitmap_rows_by_tag(host_bitmap_rows)
        cls.gun = mb.donor_tag(cls.donor, "weap", mb.GUN_PATH)
        cls.type_donor = mb.donor_tag(cls.donor, "mode", mb.TYPE_PATH)

    def fresh(self):
        tags = self.mb.Tags(self.host_ti, self.donor["tagindex"])
        tags.host_bitmaps = self.host_bitmaps
        return tags, self.mb.Pieces()

    def test_tags_refuse_a_host_row_they_would_replace_and_reuse_a_same_named_one(self):
        tags, _pieces = self.fresh()
        cls, name, _f = self.donor["tagindex"][self.type_donor]
        tags.where[(cls, name)] = 0
        with self.assertRaises(ValueError):
            tags.new(self.type_donor)
        snd = next(i for i, (c, n, _f) in enumerate(self.donor["tagindex"]) if c == b"!dns" and n == "sound\\sfx\\weapons\\plasma rifle\\fire")
        host = next(i for i, (c, n, _f) in enumerate(self.host_ti) if c == b"!dns" and n == "sound\\sfx\\weapons\\plasma rifle\\fire")
        self.assertEqual(self.fresh()[0].ident(snd), host)

    def test_vehicle_type_is_appended_after_the_host_types(self):
        tags, _pieces = self.fresh()
        model, new_index = self.mb.append_vehicle(self.host_vehicles, self.donor["vehicles"], tags, 1, 2)
        self.assertEqual(new_index, len(self.host_vehicles["types"]))
        blob = self.ev.pack(model)
        self.assertEqual(self.ev.pack(self.ev.unpack(blob)), blob)
        t = model["types"][new_index]
        self.assertEqual(t["path"], self.mb.TYPE_PATH)
        self.assertLessEqual(t["first_point"] + t["point_count"], len(model["points"]))
        self.assertLessEqual(t["first_seat"] + t["seat_count"], len(model["seats"]))
        self.assertLessEqual(t["first_sphere"] + t["sphere_count"], len(model["spheres"]))
        self.assertEqual(model["seats"][t["first_seat"]]["weapon_tag"], tags.memo[self.gun])
        for name in ("points", "powered", "seats", "spheres", "camera_tracks", "physics"):
            self.assertEqual(model[name][:len(self.host_vehicles[name])], self.host_vehicles[name])

    def test_model_copy_differs_from_the_donor_only_in_its_tag_fields(self):
        """The copied DCMD is the donor's bytes, except the tag words the step renames: each shader's tag (@0) and base bitmap (@8), each detail bitmap (@0)."""
        tags, pieces = self.fresh()
        new = self.mb.import_model(self.donor, tags, pieces, self.type_donor)
        dst = bytearray(dict(pieces.models)[new])
        src = bytearray(self.donor["models"][self.type_donor])
        self.assertEqual(len(dst), len(src))
        offs = struct.unpack_from("<9I", src, 36)
        detail_at, detail_count = struct.unpack_from("<II", src, 72)
        env_at, env_count = struct.unpack_from("<II", src, 80)
        for buf in (src, dst):
            for k in range(struct.unpack_from("<H", src, 12)[0]):
                for at in (offs[4] + 16 * k, offs[4] + 16 * k + 8):
                    buf[at:at + 4] = b"\0\0\0\0"
            for k in range(detail_count):
                buf[detail_at + 20 * k:detail_at + 20 * k + 4] = b"\0\0\0\0"
            for k in range(env_count if env_at else 0):   # the env row's cube bitmap (word 0 of its 56 B)
                buf[env_at + 56 * k:env_at + 56 * k + 4] = b"\0\0\0\0"
        self.assertEqual(bytes(dst), bytes(src))

    def test_anims_keep_the_kind_prefix_and_rename_the_antr(self):
        tags, pieces = self.fresh()
        vt = next(t for t in self.donor["vehicles"]["types"] if t["path"] == self.mb.TYPE_PATH)
        model_new, antr_new = tags.new(vt["model_tag"]), tags.new(vt["antr_tag"])
        keys = self.mb.import_anims(self.donor, pieces, vt["antr_tag"], antr_new, vt["model_tag"], model_new)
        self.assertTrue(keys)
        self.assertTrue(all((k & 0x0FFFFFFF) in (antr_new, model_new) for k in keys))
        self.assertEqual(struct.unpack_from("<I", dict(pieces.anims)[model_new], 4)[0], antr_new)

    def test_weapons_append_passes_the_block_chain_and_is_repeatable(self):
        version = struct.unpack_from("<H", self.host_weapons, 4)[0]
        if version != self.mb.WEAPON_VERSION:
            self.skipTest(f"bloodgulch weapons.bin is version {version}, the exporter writes {self.mb.WEAPON_VERSION}: rebuild bloodgulch")
        tags, pieces = self.fresh()
        out, report = self.mb.append_weapons(self.host_weapons, self.donor, self.gun, tags, pieces)
        h = self.mb.check_weapons(out)
        host_h = self.mb.split_weapons(self.host_weapons)[0]
        self.assertEqual(h["trigger_count"], host_h["trigger_count"] + 2)
        self.assertEqual(h["projectile_count"], host_h["projectile_count"] + 2)
        again, _ = self.mb.append_weapons(self.host_weapons, self.donor, self.gun, *self.fresh())
        self.assertEqual(again, out)

    def test_halo_ce_effects_extend_the_camera_and_rumble_sections(self):
        """The bolt's hit and the fuel rod blast get rows from the b30 damage effects; the host's
        rows and tables stay, the hit tables grow by the two projectiles"""
        import mp_h2_guns as guns
        import mp_h2_weapons as mh
        import h2_scopes
        mb = self.mb
        kinds, first, count = len(guns.GUNS), 15, 12
        parts = [{}] * kinds
        tail = (bytes(struct.calcsize(mh.H2_ROW) * kinds + mb.H2_VITALS_BYTES + mb.H2_BLASTS_BYTES)
                + h2_scopes.empty_section(kinds) + mh.cam_section(parts, first, count)
                + mh.lunge_section(None) + mh.rumble_section(parts, first, count))
        bolt = mb.donor_tag(self.donor, "proj", "vehicles\\banshee\\banshee bolt")
        rod = mb.donor_tag(self.donor, "proj", "vehicles\\banshee\\banshee fuel rod")
        rows = mb.effect_rows(self.donor, [bolt, rod])
        self.assertEqual(sorted(rows[0][0]), [])                    # the bolt moves no camera
        self.assertEqual(sorted(rows[1][0]), [mb.SLOT_AREA])        # the shock wave's shake
        self.assertEqual(sorted(rows[0][1]), [mb.SLOT_IMPACT])
        self.assertEqual(sorted(rows[1][1]), [mb.SLOT_AREA])
        out, sizes = mb.append_effects(tail, kinds, first + count, rows)
        _head, sections = mb.split_tail(out, kinds)
        sec = dict(sections)
        rrows, _fire, hit, rfirst = mh.unpack_rumble(sec[b"RMB1"])
        self.assertEqual((len(rrows), rfirst, len(hit)), (2, first, 4 * (count + 2)))
        self.assertEqual(list(hit[-8:]), [0, 255, 255, 255, 255, 255, 1, 255])
        bolt_row = struct.unpack(mh.RMB_ROW, rrows[0])
        self.assertEqual(bolt_row[6:10], (1, 1, mh.RMB_MODEL_CE, 0))   # early curves, OpenCE model
        self.assertEqual(struct.unpack(mh.RMB_ROW, rrows[1])[10], 2.0)   # the explosion's cutoff
        cam = struct.unpack(mh.CAM_HEAD, sec[b"CAM1"][:16])
        self.assertEqual((cam[2], cam[3], cam[4]), (1, first, count + 2))
        shake = struct.unpack(mh.CAM_ROW, sec[b"CAM1"][16:16 + struct.calcsize(mh.CAM_ROW)])
        self.assertEqual((shake[5], round(shake[6], 3), shake[8], shake[10]), (1.5, 0.1, 8.0, 3))
        self.assertEqual(sizes["LNG1"], len(mh.lunge_section(None)))
        with self.assertRaises(ValueError):
            mb.append_effects(tail, kinds, first + count + 1, rows)   # a gap before the Banshee

    def test_collision_row_is_appended_for_the_banshee_type(self):
        index = next(i for i, t in enumerate(self.donor["vehicles"]["types"]) if t["path"] == self.mb.TYPE_PATH)
        (pak, feat), count = self.mb.append_coll((ASSETS / "bloodgulch" / "vehcoll.pak").read_bytes(), (ASSETS / "bloodgulch" / "vehfeat.pak").read_bytes(),
                                                self.donor, index)
        rows, _parts, _feats = self.mb.read_coll(pak, feat)
        self.assertEqual(len(rows), len(self.host_vehicles["types"]) + 1)
        self.assertEqual(rows[-1][1], count)


if __name__ == "__main__":
    unittest.main()
