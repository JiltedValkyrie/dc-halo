"""Level placement overrides: .pl byte 29, the placements.json editor database, staleness rejection."""
import json
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_placements as pl  # noqa: E402
import cutscene_profiles as cp  # noqa: E402


class FakeScenario(dict):
    """scn['scenery'] etc. as plain dict rows; mirrors the halotags fields convert_placements reads."""


def row(palette, pos, name=-1, flags=0, variant=0, rot=(0.0, 0.0, 0.0), **extra):
    return {"type": palette, "name": name, "not placed": flags, "desired permutation": variant,
            "position": list(pos), "rotation": list(rot), **extra}


def scenario():
    scn = FakeScenario({table: [] for table, _ in pl.KINDS})
    scn["object names"] = [{"name": "door_a"}, {"name": "lamp"}]
    scn["scenery"] = [row(0, (1, 1, 1), name=1, flags=1, variant=3, **{"bsp indices": 3}),   # script-created, named, in a10a+a10b
                      row(1, (5, 5, 5)), row(9, (6, 6, 6)),                                 # palette 9: unresolved model
                      row(0, (500, 500, 500))]                                              # outside every BSP
    scn["machines"] = [row(0, (2, 2, 2), name=0, rot=(1.5, 0.2, 0.1))]
    scn["bipeds"] = [row(0, (3, 3, 3))]
    scn["vehicles"] = [row(0, (4, 4, 4))]
    return scn


PALETTES = {"scenery palette": [100, 101], "machine palette": [200], "biped palette": [300], "vehicle palette": [169],
            "equipment palette": [], "weapon palette": [], "control palette": [], "light fixture palette": []}
BOXES = {"a10a": (np.array([[0, 0, 0]], np.float32), np.array([[3, 3, 3]], np.float32)),
         "a10b": (np.array([[0, 0, 0]], np.float32), np.array([[10, 10, 10]], np.float32))}


def records():
    return pl.placement_records(scenario(), PALETTES)


class PlacementDatabaseTests(unittest.TestCase):
    def test_every_scenario_placement_is_a_row_and_none_are_dropped(self):
        rows = records()
        self.assertEqual(len(rows), 4 + 1 + 1 + 1)
        self.assertEqual([r["id"] for r in rows][:5], ["scenery:0", "scenery:1", "scenery:2", "scenery:3", "biped:0"])
        unresolved = next(r for r in rows if r["id"] == "scenery:2")
        self.assertIsNone(unresolved["model_tag"])   # kept in the database, only the .pl skips it

    def test_fields(self):
        first = records()[0]
        self.assertEqual((first["kind"], first["kind_id"], first["block_index"], first["name"], first["name_index"]),
                         ("scenery", 0, 0, "lamp", 1))
        self.assertEqual((first["palette_index"], first["model_tag"], first["variant"], first["on_bsp_flags"]), (0, 100, 3, 3))
        self.assertEqual((first["placement_flags"], first["not_automatic"]), (1, True))
        self.assertEqual(first["pos"], [1, 1, 1])
        machine = next(r for r in records() if r["kind"] == "machine")
        self.assertEqual((machine["name"], machine["rot"], machine["not_automatic"]), ("door_a", [1.5, 0.2, 0.1], False))
        self.assertIsNone(machine["on_bsp_flags"])   # only scenery exports a BSP bitmask

    def test_bsp_membership_and_campaign_flag(self):
        rows = records()
        pl.build_pl(rows, BOXES)
        by_id = {r["id"]: r for r in rows}
        self.assertEqual(by_id["scenery:0"]["bsps"], ["a10a", "a10b"])   # one placement, two BSP lists
        self.assertEqual(by_id["scenery:1"]["bsps"], ["a10b"])
        self.assertEqual(by_id["scenery:3"]["bsps"], [])                  # outside every BSP: nobody loads it
        self.assertTrue(by_id["scenery:0"]["in_campaign"])
        self.assertFalse(by_id["scenery:3"]["in_campaign"])
        self.assertFalse(by_id["biped:0"]["in_campaign"])                 # campaign mode skips .pl bipeds and vehicles
        self.assertFalse(by_id["vehicle:0"]["in_campaign"])
        self.assertTrue(by_id["machine:0"]["in_campaign"])

    def test_json_serializable(self):
        rows = records()
        pl.build_pl(rows, BOXES)
        self.assertEqual(json.loads(json.dumps(rows))[0]["id"], "scenery:0")


class RepresentationByteTests(unittest.TestCase):
    def rows_for(self, profile):
        rows = records()
        issues, applied = pl.apply_profile(rows, profile)
        files = pl.build_pl(rows, BOXES)
        return rows, issues, applied, files

    def test_default_rows_are_byte_identical_to_the_old_32_byte_format(self):
        # The row grew to 48 bytes for the halo block (bytes 32-47); its first 32 bytes are unchanged, and the halo
        # block is all zero (no halo = brightness 0, the loader's gate) when no profile row sets one.
        _, _, _, files = self.rows_for(None)
        for rows in files.values():
            for packed in rows:
                self.assertEqual(len(packed), 48)
                self.assertEqual(packed[32:], bytes(16))
                head = packed[:32]
                model, *values, kind, rep = struct.unpack("<I6fBB2x", head)
                if kind in (5, 6):   # machines and controls (doors, gates ...) are always written as Model, never a card
                    self.assertEqual(head[29], 1)
                    continue
                self.assertEqual(head[29], 0)
                self.assertEqual(head, struct.pack("<I6fB3x", model, *values, kind))   # what the old writer produced

    def test_profile_rows_become_byte_29_in_every_bsp_that_lists_them(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), "card")
        cp.set_placement_override(profile, "machine", 0, 200, (2, 2, 2), "mesh")
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual(issues, [])
        self.assertEqual(applied, {"scenery:0": 2, "machine:0": 1})
        for short in ("a10a", "a10b"):   # scenery:0 sits in both BSPs: both rows carry the card byte
            carded = [p for p in files[short] if struct.unpack_from("<I", p)[0] == 100 and p[28] == 0]
            self.assertTrue(carded and all(p[29] == 2 for p in carded), short)
        machine = [p for p in files["a10a"] if p[28] == 5]
        self.assertEqual([p[29] for p in machine], [1])
        untouched = [p for p in files["a10b"] if struct.unpack_from("<I", p)[0] == 101]
        self.assertEqual([p[29] for p in untouched], [0])

    def test_stale_rows_are_rejected_never_applied(self):
        for change in ({"pos": [1, 1, 2]}, {"model_tag": 101}, {"block_index": 40}, {"kind": "biped", "block_index": 9}):
            profile = cp.default_profile()
            profile["placements"] = [{"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1],
                                      "representation": "card", **change}]
            _, issues, applied, _ = self.rows_for(profile)
            self.assertEqual([i.code for i in issues], ["placement_stale"], change)
            self.assertEqual(applied, {})

    def test_model_and_card_requests_on_a_vehicle_model_are_written(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "vehicle", 0, 169, (4, 4, 4), "mesh")   # Model names the default: byte 29 == 1
        names = {169: "vehicles" + chr(92) + "warthog" + chr(92) + "warthog"}
        issues, applied = pl.apply_profile(records(), profile, names)
        self.assertEqual(issues, [])
        self.assertEqual(applied, {"vehicle:0": 1})
        cp.set_placement_override(profile, "vehicle", 0, 169, (4, 4, 4), "card")   # Card on a vehicle: a request like any other
        issues, applied = pl.apply_profile(records(), profile, names)
        self.assertEqual((issues, applied), ([], {"vehicle:0": 2}))

    def test_duplicate_and_unknown_representation(self):
        profile = cp.default_profile()
        good = {"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1], "representation": "card"}
        profile["placements"] = [good, dict(good)]
        self.assertEqual([i.code for i in self.rows_for(profile)[1]], ["placement_duplicate"])
        profile["placements"] = [{**good, "representation": "wire"}]
        self.assertEqual([i.code for i in self.rows_for(profile)[1]], ["representation_unknown"])

    def test_rows_with_no_model_or_outside_all_bsps_are_not_written_but_stay_in_the_database(self):
        rows, _, _, files = self.rows_for(None)
        written = sum(len(v) for v in files.values())
        self.assertEqual(written, 3 + 5)   # a10a: scenery:0, machine, biped. a10b: those + scenery:1 + vehicle (scenery:2/3 never)
        self.assertEqual(len(rows), 7)

    def test_not_automatic_rows_are_still_written_but_flagged(self):
        # fidelity finding (OpenCE object_new_from_scenario skips them): reported, not changed here
        rows, _, _, files = self.rows_for(None)
        flagged = next(r for r in rows if r["id"] == "scenery:0")
        self.assertTrue(flagged["not_automatic"])
        self.assertIn(100, {struct.unpack_from("<I", p)[0] for p in files["a10a"]})

    def test_cull_distance_lands_in_bytes_30_31_as_tenths(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), None, cull_distance=12.34)
        cp.set_placement_override(profile, "scenery", 1, 101, (5, 5, 5), "card", cull_distance=6553.5)
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual(issues, [])
        self.assertEqual(applied, {"scenery:1": 2})            # a cull-only row sets no representation byte
        by_id = {r["id"]: r for r in rows}
        self.assertEqual((by_id["scenery:0"]["pl_cull"], by_id["scenery:0"]["pl_representation"]), (123, 0))
        self.assertEqual(by_id["scenery:1"]["pl_cull"], 65535)
        for short in ("a10a", "a10b"):
            packed = next(p for p in files[short] if struct.unpack_from("<I", p)[0] == 100 and p[28] == 0)
            self.assertEqual(struct.unpack_from("<H", packed, 30)[0], 123)
            self.assertEqual(len(packed), 48)
        packed = next(p for p in files["a10b"] if struct.unpack_from("<I", p)[0] == 101)
        self.assertEqual((packed[29], struct.unpack_from("<H", packed, 30)[0]), (2, 65535))
        untouched = next(p for p in files["a10a"] if p[28] == 5)
        self.assertEqual(struct.unpack_from("<H", untouched, 30)[0], 0)

    def test_lod_lands_in_byte_29_bits_2_3(self):
        """.pl byte 29: representation in bits 0-1, the profile's character LOD in bits 2-3 (src/level.c placement_lod_byte)."""
        profile = cp.default_profile()
        cp.set_placement_override(profile, "biped", 0, 300, (3, 3, 3), None, lod="low")
        cp.set_placement_override(profile, "scenery", 1, 101, (5, 5, 5), "card", lod="high")
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual(issues, [])
        self.assertEqual(applied, {"scenery:1": 2})                # a lod-only row sets no representation
        by_id = {r["id"]: r for r in rows}
        self.assertEqual((by_id["biped:0"]["pl_lod"], by_id["biped:0"]["pl_representation"]), (2, 0))
        biped = next(p for p in files["a10a"] if p[28] == 1)
        self.assertEqual(biped[29], 2 << 2)
        box = next(p for p in files["a10b"] if struct.unpack_from("<I", p)[0] == 101)
        self.assertEqual((box[29] & 3, box[29] >> 2), (2, 1))
        self.assertTrue(all(p[29] == 0 for p in files["a10a"] if p[28] not in (1, 5)))   # untouched rows stay 0
        profile["placements"] = [{"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1], "lod": "mid"}]
        rows, issues, _, _ = self.rows_for(profile)
        self.assertEqual([i.code for i in issues], ["lod_unknown"])
        self.assertEqual(next(r for r in rows if r["id"] == "scenery:0")["pl_lod"], 0)

    def test_lod_is_written_for_every_kind_not_only_characters(self):
        """User decision C (2026-10-19): the per-instance detail choice applies to every non-hero model, so a machine (door),
        a vehicle row and plain scenery carry it in byte 29 bits 2-3 like a biped, and the validator accepts it."""
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 0, 200, (2, 2, 2), None, lod="low")
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), None, lod="high")
        cp.set_placement_override(profile, "vehicle", 0, 169, (4, 4, 4), None, lod="low")
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual(issues, [])
        by_id = {r["id"]: r for r in rows}
        self.assertEqual((by_id["machine:0"]["pl_lod"], by_id["scenery:0"]["pl_lod"], by_id["vehicle:0"]["pl_lod"]), (2, 1, 2))
        machine = next(p for p in files["a10a"] if p[28] == 5)
        self.assertEqual((machine[29] & 3, machine[29] >> 2), (1, 2))                 # a machine stays a Model, LOD low
        scenery = next(p for p in files["a10a"] if struct.unpack_from("<I", p)[0] == 100 and p[28] == 0)
        self.assertEqual(scenery[29] >> 2, 1)
        ctx = cp.ProfileContext(inventory=scenario(), model_rows=[
            {"tag": 200, "name": "devices/door"}, {"tag": 100, "name": "scenery/box"}, {"tag": 169, "name": "vehicles/ghost"}])
        errors = [i.code for i in cp.check_profile(profile, ctx=ctx) if i.severity == cp.ERROR]
        self.assertEqual(errors, [])

    def test_cull_distance_out_of_range_is_rejected(self):
        for bad in (-1, 0.01, 7000, "far", True):
            profile = cp.default_profile()
            profile["placements"] = [{"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1], "cull_distance": bad}]
            rows, issues, _, _ = self.rows_for(profile)
            self.assertEqual([i.code for i in issues], ["cull_distance_invalid"], bad)
            self.assertEqual(next(r for r in rows if r["id"] == "scenery:0")["pl_cull"], 0)
        with self.assertRaises(ValueError):
            cp.set_placement_override(cp.default_profile(), "scenery", 0, 100, (1, 1, 1), None, cull_distance=99999)

    def test_disabled_rows_are_left_out_of_every_pl_but_stay_in_the_database(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), None, disabled=True)
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual(issues, [])
        self.assertEqual(applied, {})
        gone = next(r for r in rows if r["id"] == "scenery:0")
        self.assertTrue(gone["pl_disabled"])
        self.assertEqual(gone["bsps"], [])
        self.assertFalse(gone["in_campaign"])
        for short in ("a10a", "a10b"):
            self.assertNotIn(100, {struct.unpack_from("<I", p)[0] for p in files[short] if p[28] == 0})
        self.assertEqual(sum(len(v) for v in files.values()), (3 + 5) - 2)   # scenery:0 was in both BSPs

    def test_devices_cannot_be_disabled(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 0, 200, (2, 2, 2), None, disabled=True)
        rows, issues, _, files = self.rows_for(profile)
        self.assertEqual([i.code for i in issues], ["disabled_device"])
        self.assertEqual([p[28] for p in files["a10a"] if p[28] == 5], [5])   # still written
        profile["placements"] = [{"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1], "disabled": "yes"}]
        self.assertEqual([i.code for i in self.rows_for(profile)[1]], ["disabled_invalid"])

    def test_offset_moves_only_the_packed_row(self):
        """The editor offset is added to the written position / yaw; the database keeps the scenario pose (BSP membership, staleness)."""
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 1, 101, (5, 5, 5), None, offset=[0.5, -1.0, 2.0], yaw_offset=90)
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual((issues, applied), ([], {}))                  # an offset-only row sets no representation
        by_id = {r["id"]: r for r in rows}
        self.assertEqual((by_id["scenery:1"]["pl_offset"], by_id["scenery:1"]["pl_yaw_offset"]), ([0.5, -1.0, 2.0], 90))
        self.assertEqual(by_id["scenery:1"]["pos"], [5, 5, 5])         # placements.json keeps the scenario position
        self.assertEqual(by_id["scenery:0"]["pl_offset"], [0.0, 0.0, 0.0])
        packed = next(p for p in files["a10b"] if struct.unpack_from("<I", p)[0] == 101)
        _, x, y, z, yaw, pitch, roll = struct.unpack_from("<I6f", packed)
        self.assertEqual((x, y, z), (5.5, 4.0, 7.0))
        self.assertAlmostEqual(yaw, np.pi / 2, places=5)
        self.assertEqual((pitch, roll, len(packed)), (0.0, 0.0, 48))
        plain = next(p for p in files["a10a"] if p[28] == 5)
        self.assertEqual(struct.unpack_from("<3f", plain, 4), (2.0, 2.0, 2.0))            # untouched rows are as before

    def test_offset_refuses_devices_named_rows_and_bad_values(self):
        for kind, block, tag, pos in (("machine", 0, 200, (2, 2, 2)), ("scenery", 0, 100, (1, 1, 1))):
            profile = cp.default_profile()
            cp.set_placement_override(profile, kind, block, tag, pos, None, offset=[1, 0, 0])
            self.assertEqual([i.code for i in self.rows_for(profile)[1]], ["offset_device" if kind == "machine" else "offset_named"])
        for bad in ({"offset": [1, 2]}, {"offset": [501, 0, 0]}, {"yaw_offset": 999}):
            profile = cp.default_profile()
            profile["placements"] = [{"kind": "scenery", "block_index": 1, "model_tag": 101, "pos": [5, 5, 5], **bad}]
            self.assertEqual([i.code for i in self.rows_for(profile)[1]], ["offset_invalid"], bad)

    def test_representation_edit_keeps_cull_and_cull_edit_keeps_representation(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), "card", cull_distance=20)
        row = cp.placement_override(profile, "scenery", 0)
        self.assertEqual((row["representation"], row["cull_distance"]), ("card", 20.0))
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), None)            # everything Default: row gone
        self.assertEqual(profile["placements"], [])
        cp.set_placement_override(profile, "scenery", 0, 100, (1, 1, 1), None, cull_distance=0)
        self.assertEqual(profile["placements"], [])                                       # 0 means Default too

    def test_halo_lands_in_bytes_32_to_47_as_quantized_fields(self):
        """profile halo -> .pl bytes 32-47 (cp.HALO_STRUCT): u8 fixed-point fields, x/y/z tenths of a wu, top in flags bit 0."""
        profile = cp.default_profile()
        halo = {"brightness": 2.0, "size": 1.2, "feather": 0.25, "depth": 3.0, "hue": 90, "x": 0.5, "y": -1.0, "z": 2.0, "top": True}
        cp.set_placement_override(profile, "scenery", 1, 101, (5, 5, 5), None, halo=halo)
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual((issues, applied), ([], {}))                 # a halo-only row sets no representation byte
        self.assertEqual(next(r for r in rows if r["id"] == "scenery:1")["pl_halo"]["hue"], 90.0)
        packed = next(p for p in files["a10b"] if struct.unpack_from("<I", p)[0] == 101)
        self.assertEqual(len(packed), 48)
        fields = cp.HALO_STRUCT.unpack_from(packed, 32)
        # brightness 2.0 of 2.0 -> 255, size 1.2 of 6.0 -> 51, feather 0.25 -> 64, depth 3.0 of 12.0 -> 64, hue 90 of 360 -> 64,
        # top -> flags 1, offset (0.5, -1.0, 2.0) wu -> (5, -10, 20) tenths
        self.assertEqual(fields, (255, 51, 64, 64, 64, 1, 0, 0, 5, -10, 20))
        plain = next(p for p in files["a10a"] if p[28] == 5)
        self.assertEqual(plain[32:], bytes(16))                       # rows without a halo keep the zero tail

    def test_invalid_halo_is_reported_and_the_row_is_not_applied(self):
        profile = cp.default_profile()
        profile["placements"] = [{"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1],
                                  "representation": "card", "cull_distance": 12, "halo": {"brightness": 1, "hue": 9999}}]
        rows, issues, applied, files = self.rows_for(profile)
        self.assertEqual([i.code for i in issues], ["halo_invalid"])
        self.assertEqual(applied, {})                                 # the whole row is skipped, its card and cull too
        by_id = {r["id"]: r for r in rows}
        self.assertIsNone(by_id["scenery:0"]["pl_halo"])
        self.assertEqual(by_id["scenery:0"]["pl_cull"], 0)
        for short in ("a10a", "a10b"):
            packed = [p for p in files[short] if struct.unpack_from("<I", p)[0] == 100]
            self.assertTrue(packed, short)
            self.assertTrue(all(p[29] == 0 and p[32:] == bytes(16) for p in packed), short)

    def test_real_database_matches_the_inventory(self):
        database = ROOT / "assets_build/a10/placements.json"
        inventory = ROOT / "assets_build/a10/campaign/inventory.json"
        if not database.is_file() or not inventory.is_file():
            self.skipTest("placements.json not built yet (run tools/assets/convert_placements.py)")
        rows, inv = json.loads(database.read_text()), json.loads(inventory.read_text())
        tables = {"scenery": "scenery", "biped": "bipeds", "vehicle": "vehicles", "equipment": "equipment",
                  "weapon": "weapons", "machine": "machines", "control": "controls"}
        for r in rows:
            source = inv[tables[r["kind"]]][r["block_index"]]
            self.assertEqual(r["pos"], source["position"])
            self.assertEqual(r["name_index"], source["name"])
            self.assertEqual(r["placement_flags"], source["not placed"])
        named = [r for r in rows if r["name"]]
        for r in named:   # block index == the 'object index' of the named object (verified for all 376 named placements)
            entry = inv["object names"][r["name_index"]]
            self.assertEqual((cp.normalize_object_kind(entry["object type"]), entry["object index"]), (r["kind"], r["block_index"]))


if __name__ == "__main__":
    unittest.main()
