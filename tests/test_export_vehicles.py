"""P-B1: vehicles.bin 'DCVH' and the vehicle side blobs of anims.pak (docs/archive/feature/VEHICLES_SPEC.md D5).

The format tests (struct sizes, pack / unpack, the reader's refusals, the keys) need nothing built.  The a30 tests read the built
assets_build/a30 files and skip when they are absent; rebuild with `python tools/assets/build_map.py --map a30 --only models,anims,vehicles`."""
import json
import math
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build" / "a30"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
if INVADER:
    import build_map as bm   # noqa: E402
else:
    bm = None
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None


def sample_model():
    """a tiny two-type model that exercises every table"""
    t = dict.fromkeys(ev._TYPE_KEYS, 0)
    t.update(path="vehicles\\test\\jeep", vehi_tag=7, model_tag=8, antr_tag=9, phys_tag=10, coll_tag=ev.NONE, vehicle_type=1, type_flags=0,
             max_fwd=0.255, bounding_offset=(0.0, 0.0, 0.1), seat_accel_scale=(200.0, 200.0, 150.0), powered_seat_up=1.0, powered_seat_down=0.1,
             first_point=0, point_count=2, first_powered=0, powered_count=1, first_susp=0, susp_count=1, first_seat=0, seat_count=1,
             steering_clip=3, ground_speed_clip=-1, steer_yaw_bound=0.6, steer_frames=3, speed_frames=0, marker_engine=-1, marker_headlight=4,
             marker_taillight=5, icon_text=16, lod_cutoff=(0.0, 50.0, 80.0, 120.0, 250.0))
    u = dict(t, path="vehicles\\test\\plane", vehicle_type=3, type_flags=1, first_point=2, point_count=0, first_powered=1, powered_count=0,
             first_susp=1, susp_count=0, first_seat=1, seat_count=1)
    phys = dict.fromkeys(("mass", "moment_scale", "density", "gravity_scale", "ground_friction", "ground_depth", "ground_damp", "ground_k1", "ground_k0",
                          "water_friction", "water_depth", "water_density", "air_friction", "xx", "yy", "zz", "radius"), 1.0)
    phys.update(com=(0.1, 0.0, 0.3), inertia=tuple(float(i) for i in range(9)), inertia_inverse=tuple(float(-i) for i in range(9)), radius=-1.0)
    point = {"powered_index": -1, "node": 2, "flags": 1, "mass": 204.0, "position": (1.0, 2.0, 3.0), "forward": (1.0, 0.0, 0.0), "up": (0.0, 0.0, 1.0),
             "radius": 0.3, "friction_type": 1, "friction_par": 0.4, "friction_perp": 0.6}
    seat = {"label": "W-driver", "marker": "driver", "camera_marker": "", "marker_index": 4, "icon_text": 13, "flags": 20, "yaw_rate": 0.03, "pitch_rate": 0.01,
            "pitch_autolevel": -0.3, "pitch_min": -0.5, "pitch_max": 0.2, "yaw_min": 0.0, "yaw_max": 0.0, "camera_track": 0, "weapon_tag": ev.NONE,
            "enter_offset": (0.01, 0.38, 0.0)}
    return {"types": [t, u], "physics": [phys, phys], "points": [point, dict(point, node=3)],
            "powered": [{"flags": 1, "antigrav_strength": 0.0, "offset": 0.0, "height": 0.0, "damp": 0.0, "k1": 0.0, "k0": 0.0}],
            "suspension": [{"point_index": 1, "clip": 2, "extension": -0.3, "compression": -0.1}],
            "seats": [seat, dict(seat, label="P-driver", flags=20 | ev.SEAT_NOT_ENTERABLE, camera_track=-1)],
            "placements": [{"block_index": 0, "type": 0, "name_index": 3, "flags": 1, "variant": 0, "team": 0, "pos": (1.0, 2.0, 3.0), "rot": (0.5, 0.0, 0.0),
                            "body_vitality": 0.0, "bsp_mask": 1},
                           {"block_index": 1, "type": 1, "name_index": -1, "flags": 0, "variant": 0, "team": 0, "pos": (4.0, 5.0, 6.0), "rot": (0.0, 0.0, 0.0),
                            "body_vitality": 1.0, "bsp_mask": 0xFFFF}],
            "camera_tracks": [[(float(i), 0.5, -1.0) for i in range(9)]],
            "materials": [(0.0, 0.0, 0.0, 0.0, 0.0)] * 30 + [(0.125, 0.0, 0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 0.0, 0.0)]}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class FormatTests(unittest.TestCase):
    def test_struct_sizes_are_the_spec_constants(self):
        """SPEC D5: HEADER 52, TYPE 184, PHYSICS 152, POINT 60, POWERED 28, SUSPENSION 12, SEAT 152, PLACEMENT 44, CAMERA_TRACK 108, MATERIAL 20"""
        self.assertEqual({k: s.size for k, (s, _) in ev.SIZES.items()},
                         dict(HEADER=64, HEADER_V3=60, DRIVER=24, AIM=24, TYPE=244, PHYSICS=152, POINT=60, POWERED=28, SUSPENSION=12, SEAT=152, PLACEMENT=44, CAMERA_TRACK=108, MATERIAL=20,
                              SPHERE=16))   # v2 (CE fidelity F): header + off_spheres, type row + body / AI tail, the hull spheres
        self.assertEqual((ca.VEHICLE_HEAD.size, ca.VEHICLE_SUSPENSION.size, ca.RIDER_HEAD.size, ca.RIDER_ROW.size), (24, 4, 12, 48))

    def test_round_trip_keeps_every_field(self):
        model = sample_model()
        blob = ev.pack(model)
        self.assertEqual(blob[:4], b"DCVH")
        back = ev.unpack(blob)
        self.assertEqual(ev.pack(back), blob)
        self.assertEqual([t["path"] for t in back["types"]], ["vehicles\\test\\jeep", "vehicles\\test\\plane"])
        self.assertEqual(back["seats"][0]["label"], "W-driver")
        self.assertEqual(back["seats"][1]["flags"] & ev.SEAT_NOT_ENTERABLE, ev.SEAT_NOT_ENTERABLE)
        self.assertEqual(back["placements"][1]["name_index"], -1)
        self.assertEqual(back["camera_tracks"][0][8], (8.0, 0.5, -1.0))
        self.assertAlmostEqual(back["materials"][30][0], 0.125)
        self.assertEqual(back["physics"][0]["com"], (float(struct.unpack("<f", struct.pack("<f", 0.1))[0]), 0.0, float(struct.unpack("<f", struct.pack("<f", 0.3))[0])))
        self.assertEqual(len(blob) % 4, 0)

    def test_tables_are_four_byte_aligned_and_in_order(self):
        blob = ev.pack(sample_model())
        offsets = struct.unpack_from("<13I", blob, 12)
        self.assertTrue(all(o % 4 == 0 for o in offsets), offsets)
        self.assertEqual(list(offsets), sorted(offsets))
        self.assertEqual(offsets[0], 64)                                     # v4 (9c AIM): the header carries the driver and the aim tables' offsets
        self.assertEqual(offsets[12] - offsets[11], 24 * 2)                   # one 24 byte driver row per type
        self.assertEqual(len(blob) - offsets[12], 24 * 2)                     # one 24 byte aim row per type, the last table

    def test_aim_rows_round_trip_and_default_to_none(self):
        model = sample_model()
        model["types"][0].update(aim_clip=7, aim_yaw_neg=2, aim_yaw_pos=2, aim_pitch_neg=1, aim_pitch_pos=1, aim_yaw_neg_delta=1.5, aim_yaw_pos_delta=1.5,
                                 aim_pitch_neg_delta=0.25, aim_pitch_pos_delta=0.5)
        back = ev.unpack(ev.pack(model))
        self.assertEqual([back["types"][0][k] for k in ev.AIM_KEYS], [7, 2, 2, 1, 1, 1.5, 1.5, 0.25, 0.5])
        self.assertEqual(tuple(back["types"][1][k] for k in ev.AIM_KEYS), ev.AIM_DEFAULT)   # a type without a turret: no clip

    def test_a_v3_file_still_reads(self):
        """9c AIM: a vehicles.bin built before v4 (no aim table) still unpacks, every type without an aiming screen"""
        blob = ev.pack(sample_model())
        offsets = list(struct.unpack_from("<13I", blob, 12))
        body = blob[ev.HEADER.size:offsets[12]]                             # drop the aim table and the last header word
        v3 = bytearray(ev.HEADER_V3.pack(blob[:4], 3, *struct.unpack_from("<HHH", blob, 6), *[o - 4 for o in offsets[:12]])) + body
        back = ev.unpack(bytes(v3))
        self.assertNotIn("aim_clip", back["types"][0])
        self.assertEqual(back["seats"][0]["label"], "W-driver")

    def test_the_reader_refuses_what_it_cannot_read(self):
        blob = ev.pack(sample_model())
        with self.assertRaises(ValueError):
            ev.unpack(b"XXXX" + blob[4:])
        with self.assertRaises(ValueError):
            ev.unpack(blob[:4] + struct.pack("<H", 1) + blob[6:])           # another version (v1: before CE fidelity F)
        with self.assertRaises(ValueError):
            ev.unpack(blob[:40])                                              # truncated header
        with self.assertRaises(ValueError):
            ev.unpack(blob[:len(blob) - 8])                                   # the last table runs past the end
        bad = bytearray(blob)
        struct.pack_into("<I", bad, 12, len(blob) + 4)                        # the first table starts outside the file
        with self.assertRaises(ValueError):
            ev.unpack(bytes(bad))

    def test_a_label_that_does_not_fit_is_refused(self):
        model = sample_model()
        model["seats"][0]["label"] = "x" * 32
        with self.assertRaises(ValueError):
            ev.pack(model)

    def test_limits_of_the_physics_block(self):
        class Fake:
            def __getitem__(self, key):
                if key == "inertial matrix and inverse":
                    return [{"matrix": [0] * 9}, {"matrix": [0] * 9}]
                if key == "mass points":
                    return [{"friction type": "point", "powered mass point": -1, "model node": 0, "flags": 0, "mass": 1.0, "position": (0, 0, 0),
                             "forward": (1, 0, 0), "up": (0, 0, 1), "radius": 0.1, "friction parallel scale": 1.0, "friction perpendicular scale": 1.0}] * 33
                if key == "powered mass points":
                    return []
                if key == "center of mass":
                    return (0, 0, 0)
                return 1.0
        with self.assertRaises(ValueError):
            ev.physics_of(Fake())     # 33 mass points: OpenCE MAXIMUM_MASS_POINTS_PER_PHYSICS is 32

    def test_dcvs_keys_share_the_dcdv_prefix_and_stay_clear_of_every_reader(self):
        """SPEC D5 container decision: DCVS = 0x20000000 | antr (DCDV's prefix, told apart by the magic).  custom_models.apply keeps every row
        >= 0x20000000, test_fp_rigs picks the hands maps by "top bits 01 and bit 29 clear", build_map GRAPH_SIBLINGS lists 0x20000000."""
        key = ca.VEHICLE_KEY | 1336
        self.assertEqual(ca.VEHICLE_KEY, ca.DEVICE_KEY)
        self.assertGreaterEqual(key, 0x20000000)
        self.assertFalse(key & 0xC0000000 == ca.ARMS_KEY and not key & 0x20000000 and key >> 30 == 1)
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn("GRAPH_SIBLINGS = (0xA0000000, 0xC0000000, 0x20000000)", text)
        self.assertIn("not (k < 0x20000000 and k >= first)", (ROOT / "tools/assets/custom_models.py").read_text(encoding="utf-8"))

    def test_dcvs_blobs_round_trip(self):
        class Anim:
            def __init__(self, name, frames):
                self.name, self.frames, self.data = name, frames, True
        anims = [Anim("a", 1), Anim("vehicle steering overlay", 3), Anim("b", 2), Anim("susp", 2)]
        index = ca.usable_index(anims)
        antr = {"vehicles": [{"animations": [{"animation": 1}] + [{"animation": -1}] * 4 + [{"animation": 2}],
                              "right frame count": 1, "left frame count": 1, "right yaw per frame": 0.6, "left yaw per frame": 0.6,
                              "down pitch frame count": 0, "up pitch frame count": 0,
                              "suspension animations": [{"mass point index": 11, "animation": 3, "full extension ground depth": -0.3,
                                                         "full compression ground depth": -0.1}]}]}
        blob, info = ca.bake_vehicle(antr, anims, index)
        back = ca.read_vehicle(blob)
        self.assertEqual((back["steering"], back["ground_speed"], back["steering_frames"], back["ground_speed_frames"]), (1, 2, 3, 2))
        self.assertAlmostEqual(back["yaw_bound"], 0.6, 5)
        self.assertEqual(back["suspensions"], [(11, 3)])
        asymmetric = json.loads(json.dumps(antr))
        asymmetric["vehicles"][0]["left yaw per frame"] = 0.3
        blob, info = ca.bake_vehicle(asymmetric, anims, index)
        self.assertEqual(ca.read_vehicle(blob)["steering"], -1)     # not representable as one bound: dropped and said so
        self.assertIsNotNone(info["steering_note"])

    def test_build_map_runs_the_vehicle_steps_only_for_a_map_with_vehicles(self):
        self.assertTrue(bm.has_vehicles("a30"))
        self.assertTrue(bm.has_vehicles("a50"))   # work item J1: the c_dropship, gun turret, pelican and wraith palette
        self.assertTrue(bm.has_vehicles("b30"))   # work item K2: the Pelicans, c_dropships and the beach Warthog
        self.assertTrue(bm.has_vehicles("d40"))   # disc 2: the Warthog of the escape
        self.assertTrue(bm.has_vehicles("b40"))   # 9c P5a: the whole palette but the Scorpion
        self.assertTrue(bm.has_vehicles("c40"))   # 9c P5a
        self.assertTrue(bm.has_vehicles("d20"))   # 2026-10-29: the Banshees (ending), Ghost and gun turret
        self.assertTrue(bm.has_vehicles("c10"))   # 2026-10-29: the five gun turrets
        for name in ("a10", "c20"):
            self.assertFalse(bm.has_vehicles(name), name)
        steps = bm.steps("a30")
        self.assertIn("--vehicle-lod", steps["models"])
        self.assertIn("--vehicles", steps["anims"])
        order = list(steps)
        self.assertLess(order.index("anims"), order.index("vehicles"))   # anims-ff (an OUTPOST contract map, build_map.ANIMS_FF_MAPS) may sit between them
        self.assertIn("--vehicles", steps["anims-ff"])   # the whole-graph copy carries the vehicle rows too
        self.assertLess(order.index("models"), order.index("vehicles"))
        self.assertLess(order.index("bsp"), order.index("vehicles"))
        for name in ("c20",):   # b40 has vehicles since 9c P5a
            other = bm.steps(name)
            self.assertNotIn("vehicles", other)
            self.assertNotIn("--vehicle-lod", other["models"])
            self.assertNotIn("--vehicles", other["anims"])
        with tempfile.TemporaryDirectory() as tmp:
            import export_vehicles
            with self.assertRaises(SystemExit):
                export_vehicles.main(["--map", "a10"])      # a10 gets no vehicles.bin

    def test_export_vehicles_bakes_the_multiplayer_vehicle_maps(self):
        """F15.v: export_vehicles gates on build_map.has_vehicles, so the MP maps that place vehicles pass and a map without them stays refused."""
        from unittest import mock
        class Passed(Exception):
            pass
        with mock.patch.object(ev.ht, "load_map", side_effect=Passed):   # the first step after the gate
            for name in bm.MP_VEHICLE_MAPS:
                self.assertTrue(bm.has_vehicles(name), name)
                with self.assertRaises(Passed, msg=name):
                    ev.main(["--map", name, "--report-only"])
            for name in ("a10", "c20"):
                with self.assertRaises(SystemExit, msg=name):
                    ev.main(["--map", name, "--report-only"])
        self.assertEqual(set(bm.MP_VEHICLE_MAPS), {"bloodgulch", "sidewinder"})

    def test_vehicles_bin_is_staged_and_the_json_twin_is_not(self):
        if not (A30 / "vehicles.bin").exists() or not bm.built("a30"):
            self.skipTest("a30 vehicles.bin not built")
        with tempfile.TemporaryDirectory() as tmp:
            bm.stage_map("a30", Path(tmp))
            files = {p.name for p in (Path(tmp) / "a30").rglob("*") if p.is_file()}
            self.assertIn("vehicles.bin", files)
            self.assertNotIn("vehicles.json", files)


@unittest.skipUnless((A30 / "vehicles.bin").exists() and (A30 / "anims.pak").exists() and (A30 / "models.pak").exists(), "a30 vehicles.bin not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.blob = (A30 / "vehicles.bin").read_bytes()
        cls.v = ev.unpack(cls.blob)
        cls.anims = (A30 / "anims.pak").read_bytes()
        cls.models = (A30 / "models.pak").read_bytes()
        count = struct.unpack_from("<I", cls.anims, 4)[0]
        cls.rows = [struct.unpack_from("<III", cls.anims, 8 + 12 * i) for i in range(count)]

    def blob_of(self, key):
        matches = [(o, s) for k, o, s in self.rows if k == key]
        self.assertEqual(len(matches), 1, hex(key))
        return self.anims[matches[0][0]:matches[0][0] + matches[0][1]]

    def test_header_and_counts(self):
        magic, version, nmat, ntype, nplace, *offsets = struct.unpack_from("<4sHHHH10I", self.blob, 0)
        self.assertEqual((magic, version, ntype, nplace), (b"DCVH", ev.VERSION, 6, 31))   # was a stale 2 (a v3 build already failed it)
        self.assertEqual(nmat, 32)                                   # one row per matg material = OpenCE material type
        self.assertLess(len(self.blob), 64 * 1024)
        self.assertEqual(ev.pack(self.v), self.blob)

    def test_types_are_the_palette(self):
        self.assertEqual([t["path"] for t in self.v["types"]],
                         ["vehicles\\warthog\\warthog", "vehicles\\banshee\\banshee", "vehicles\\pelican\\pelican", "vehicles\\c_dropship\\c_dropship",
                          "vehicles\\lifepod_entry\\lifepod_entry", "vehicles\\lifepod\\lifepod"])
        self.assertEqual([t["type_flags"] & ev.TYPE_PHYS_OLD for t in self.v["types"]], [0, 0, 1, 1, 1, 1])   # physics radius > 0: phase C
        self.assertEqual([self.v["physics"][i]["radius"] > 0 for i in range(6)], [False, False, True, True, True, True])
        counts = [sum(1 for p in self.v["placements"] if p["type"] == k) for k in range(6)]
        self.assertEqual(counts, [4, 4, 4, 14, 5, 0])               # SPEC context: warthog 4, banshee 4, pelican 4, c_dropship 14, lifepod_entry 5

    def test_warthog_matches_the_confirmed_dump(self):
        t, p = self.v["types"][0], self.v["physics"][0]
        self.assertEqual((t["point_count"], t["powered_count"], t["seat_count"], t["susp_count"]), (15, 2, 3, 4))
        self.assertEqual((t["vehicle_type"], t["vehicle_flags"], t["unit_flags"]), (1, 3281, 65))
        self.assertEqual(p["mass"], 5000.0)
        for got, want in zip(p["com"], (0.10692, 0.0, 0.32178)):
            self.assertAlmostEqual(got, want, 4)
        self.assertAlmostEqual(p["ground_friction"], 0.2, 6)
        self.assertAlmostEqual(p["ground_depth"], 0.15, 6)
        self.assertAlmostEqual(p["radius"], -1.0, 6)
        self.assertAlmostEqual(t["max_fwd"], 0.255, 6)
        self.assertAlmostEqual(t["max_rev"], 0.1, 6)
        self.assertAlmostEqual(t["accel"], 0.00275, 6)
        self.assertAlmostEqual(t["decel"], 0.011, 6)
        # degrees in the tag, radians here (units/vehicles.c vehicle_update: DEGREES_TO_RADIANS)
        self.assertAlmostEqual(t["turn_left"], math.radians(30.0), 6)
        self.assertAlmostEqual(t["turn_right"], math.radians(-30.0), 6)
        self.assertAlmostEqual(t["turn_rate"], math.radians(180.0), 6)
        self.assertEqual(t["lod_cutoff"], (0.0, 50.0, 80.0, 120.0, 250.0))   # by INDEX: k = 0 super low .. 4 super high
        self.assertEqual((t["powered_seat_up"], round(t["powered_seat_down"], 4)), (1.0, 0.1))
        points = self.v["points"][t["first_point"]:t["first_point"] + 15]
        self.assertEqual([x["powered_index"] for x in points], [-1] * 11 + [1, 1, 0, 0])
        self.assertEqual([x["friction_type"] for x in points], [0] * 11 + [1] * 4)
        self.assertAlmostEqual(sum(x["mass"] for x in points), 5000.0, 2)   # the shares sum to the total mass
        self.assertEqual([x["node"] for x in points[11:]], [14, 16, 15, 17])
        self.assertEqual(len(self.v["powered"]), 6)                          # warthog 2 + banshee 2 + lifepod_entry 2

    def test_warthog_seats(self):
        t = self.v["types"][0]
        seats = self.v["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]
        self.assertEqual([s["label"] for s in seats], ["W-driver", "W-passenger", "W-gunner"])
        self.assertEqual([s["flags"] & 0xFFFF for s in seats], [20, 96, 408])
        # the spec text expected a requires_driver bit; the Warthog tag has none (Invader bit 9 "not valid without driver" is clear on all three)
        self.assertEqual([s["flags"] & (1 << 9) for s in seats], [0, 0, 0])
        self.assertEqual([s["flags"] & ev.SEAT_NOT_ENTERABLE for s in seats], [0, 0, 0])   # the Chief's antr has w-driver / w-passenger / w-gunner enter clips
        self.assertEqual([s["marker"] for s in seats], ["driver", "passenger", "gunner"])
        self.assertTrue(all(any(abs(c) > 1e-6 for c in s["enter_offset"]) for s in seats), "an enterable seat has its enter offset")
        self.assertAlmostEqual(seats[0]["yaw_rate"], math.radians(60.0) / 30.0, 6)      # 60 deg/s, rad per tick
        self.assertAlmostEqual(seats[0]["pitch_rate"], math.radians(30.0) / 30.0, 6)
        self.assertAlmostEqual(seats[0]["pitch_autolevel"], -0.3141593, 6)
        self.assertEqual(seats[0]["weapon_tag"], ev.NONE)
        self.assertNotEqual(seats[2]["weapon_tag"], ev.NONE)                             # the gunner seat carries the vehicle's gun (D14)
        self.assertEqual([s["camera_track"] for s in seats], [0, 0, 0])

    def test_markers_point_at_the_baked_model(self):
        """seat marker indices index the DCMD marker table of THIS models.pak"""
        for t in self.v["types"][:3]:
            names, _, _, _ = ev.dcmd_tables(self.models, t["model_tag"])
            for s in self.v["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]:
                if s["marker_index"] >= 0:
                    self.assertEqual(names[s["marker_index"]], s["marker"])
                else:
                    self.assertNotIn(s["marker"], names)
        names, _, _, _ = ev.dcmd_tables(self.models, self.v["types"][0]["model_tag"])
        t = self.v["types"][0]
        self.assertEqual(names[t["marker_headlight"]], "headlights")
        self.assertEqual(names[t["marker_taillight"]], "taillights")
        self.assertEqual(t["marker_engine"], -1)                                          # the engine loop has no marker name

    def test_camera_tracks_have_nine_points_with_three_components(self):
        tracks = self.v["camera_tracks"]
        self.assertEqual(len(tracks), 4)
        self.assertTrue(all(len(tr) == 9 and all(len(p) == 3 for p in tr) for tr in tracks))
        loose = tracks[self.v["seats"][0]["camera_track"]]     # warthog_driver_loose
        self.assertAlmostEqual(loose[0][0], 0.597417, 5)
        self.assertAlmostEqual(loose[0][2], 3.543103, 5)
        self.assertAlmostEqual(loose[8][0], -1.020858, 5)
        self.assertAlmostEqual(loose[8][2], -0.180858, 5)
        self.assertTrue(any(abs(p[1]) > 0 for tr in tracks for p in tr), "the j component is stored, not assumed zero")

    def test_suspension_and_animation_clips_are_dcn2_indices_of_the_vehicle_graph(self):
        t = self.v["types"][0]
        graph = self.blob_of(ca.GRAPH_KEY | t["antr_tag"])
        nn, count = struct.unpack_from("<HH", graph, 4)
        table = 64 + ((nn * 2 + 3) & ~3)
        names = [graph[table + 48 * i:table + 48 * i + 32].split(b"\0")[0].decode() for i in range(count)]
        frames = [struct.unpack_from("<H", graph, table + 48 * i + 32)[0] for i in range(count)]
        self.assertEqual(nn, 18)                                                          # the antr has no node list: the model's 18 nodes
        self.assertEqual(names[t["steering_clip"]], "vehicle steering")
        self.assertEqual(names[t["ground_speed_clip"]], "vehicle ground-speed")
        self.assertEqual((frames[t["steering_clip"]], frames[t["ground_speed_clip"]]), (t["steer_frames"], t["speed_frames"]))
        self.assertEqual((t["steer_frames"], t["speed_frames"]), (3, 4))
        self.assertAlmostEqual(t["steer_yaw_bound"], 0.6108652, 6)
        rows = self.v["suspension"][t["first_susp"]:t["first_susp"] + 4]
        self.assertEqual([r["point_index"] for r in rows], [11, 12, 13, 14])
        self.assertEqual([names[r["clip"]] for r in rows],
                         ["suspension left back", "suspension right back", "suspension left front", "suspension right front"])
        self.assertAlmostEqual(rows[0]["extension"], -0.31445, 5)
        self.assertAlmostEqual(rows[0]["compression"], -0.13452, 5)
        # the DCVS side blob of the vehicle graph says the same
        side = ca.read_vehicle(self.blob_of(ca.VEHICLE_KEY | t["antr_tag"]))
        self.assertEqual((side["steering"], side["ground_speed"], side["steering_frames"], side["ground_speed_frames"]),
                         (t["steering_clip"], t["ground_speed_clip"], 3, 4))
        self.assertEqual(side["suspensions"], [(r["point_index"], r["clip"]) for r in rows])
        self.assertAlmostEqual(side["yaw_bound"], t["steer_yaw_bound"], 6)
        # the DCAR map of the vehicle model is the identity over the synthesised graph nodes
        dcar = self.blob_of(t["model_tag"])
        self.assertEqual(dcar[:4], b"DCAR")
        self.assertEqual(list(dcar[12:12 + 18]), list(range(18)))

    def test_the_chief_has_the_seated_clips_the_baker_found(self):
        """Settled decision 6: the driver is drawn seated.  The cyborg graph already carries the clips; DCVS kind 1 only indexes them."""
        chief = None
        for k, o, s in self.rows:
            if k & 0xE0000000 == ca.VEHICLE_KEY and self.anims[o:o + 4] == b"DCVS" and struct.unpack_from("<H", self.anims, o + 6)[0] == 1:
                rows = ca.read_riders(self.anims[o:o + s])
                if "w-driver" in rows and k & 0x1FFFFFFF == self.chief_antr():
                    chief = rows
        self.assertIsNotNone(chief, "no rider rows for the cyborg graph")
        graph = self.blob_of(ca.GRAPH_KEY | self.chief_antr())
        nn, count = struct.unpack_from("<HH", graph, 4)
        table = 64 + ((nn * 2 + 3) & ~3)
        names = [graph[table + 48 * i:table + 48 * i + 32].split(b"\0")[0].decode() for i in range(count)]
        self.assertEqual(names[chief["w-driver"]["enter"]], "W-driver enter")
        self.assertEqual(names[chief["w-driver"]["exit"]], "W-driver exit")
        self.assertEqual(names[chief["w-driver"]["idle"]], "W-driver unarmed idle")
        self.assertEqual(names[chief["w-gunner"]["idle"]], "W-gunner fixed idle")
        self.assertEqual(names[chief["w-passenger"]["enter"]], "W-passenger enter")
        for label in ("w-driver", "w-gunner", "w-passenger"):
            self.assertEqual(chief[label]["flags"] & 1, 1)
        self.assertNotIn("stand", chief)                                                  # the biped's own seats are not vehicle seats
        sizes = ca.baked_clip_bytes(graph)
        self.assertEqual(len(sizes), count)
        self.assertGreater(sizes[chief["w-driver"]["enter"]], 0)

    def chief_antr(self):
        cyborg = [t for t in json.loads((A30 / "anims.json").read_text()).items() if t[0] == "graph characters\\cyborg\\cyborg"]
        return cyborg[0][1]["antr_tag"]

    def test_anims_pak_keys_are_unique_and_a_dcvs_key_never_hides_a_dcdv(self):
        keys = [k for k, _, _ in self.rows]
        self.assertEqual(len(keys), len(set(keys)))
        for k, o, s in self.rows:
            if k & 0xE0000000 == 0x20000000:
                self.assertIn(self.anims[o:o + 4], (b"DCDV", b"DCVS", b"DCMC"), hex(k))   # DCMC: melee clips, key 0x30000000 | antr
        # no antr is both a machine's (DCDV) and a vehicle's / rider's (DCVS)
        by_antr = {}
        for k, o, s in self.rows:
            if k & 0xE0000000 == 0x20000000:
                by_antr.setdefault(k & 0x1FFFFFFF, []).append(self.anims[o:o + 4])
        self.assertTrue(all(len(v) == 1 for v in by_antr.values()))

    def test_ground_materials_apply_the_ice_scale_only(self):
        """physics/physics.c physics_compute_new multiplies the ground terms by the matg material's scale when it is > 0: a30 has one, ice"""
        rows = self.v["materials"]
        nonzero = {i: r for i, r in enumerate(rows) if any(x > 0 for x in r)}
        self.assertEqual(list(nonzero), [31])
        self.assertAlmostEqual(nonzero[31][0], 0.125, 6)
        self.assertEqual(nonzero[31][1:], (0.0, 0.0, 0.0, 0.0))
        self.assertEqual(ev.ht.schema().defs["MaterialType"]["options"][31], "ice")

    def test_placements(self):
        pl = self.v["placements"]
        self.assertEqual([p["block_index"] for p in pl], list(range(31)))
        self.assertTrue(all(p["flags"] & 1 for p in pl), "every a30 vehicle is script-created (not placed)")
        self.assertTrue(all(p["name_index"] >= 0 for p in pl))
        self.assertEqual(len({p["name_index"] for p in pl}), 31)
        self.assertTrue(all(0 < p["bsp_mask"] <= 0xFFFF for p in pl))
        jeep = [p for p in pl if p["type"] == 0]
        self.assertEqual(len(jeep), 4)
        self.assertTrue(any(abs(p["pos"][0] + 132) < 5 and abs(p["pos"][1] + 31) < 5 for p in jeep), "`jeep` near (-132, -31, 92)")

    def test_budget_report(self):
        report = json.loads((A30 / "vehicles.json").read_text())["report"]
        bud = report["budget"]
        self.assertEqual(bud["failed"], [])
        self.assertLessEqual(max(bud["vram_per_bsp"].values()), ev.LIMIT_VRAM_PER_BSP)
        self.assertLessEqual(bud["models_and_bitmaps_bytes"], ev.LIMIT_MODEL_BITMAP)
        self.assertLessEqual(bud["anims_bytes"], ev.LIMIT_ANIMS)
        self.assertEqual(report["materials"]["ice"][0], 0.125)


if __name__ == "__main__":
    unittest.main()
