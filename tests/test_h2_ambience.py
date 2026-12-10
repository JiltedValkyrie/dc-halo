"""F15.n: the hosted Halo 2 maps (Midship, Lockout, Cyclotron; mp_maps.MP_H2_HOSTED) have ambience, and the sound areas of their host cover them.
Before: sfx_enter_area("midship") failed ("BSP is not an area of sfx_index.bin": no ambience, and every play block restricted to the host's BSP, the match death voices among them,
skipped). tools/assets/h2_ambience.py bakes each map's own bed into the host's sfx/ambient.bin; tools/assets/sfx_areas.py makes the arena an area that shares the host BSP's blocks;
build_map.stage_mp_hosted marks the staged .dcb's clusters with background sound palette 0. The data tests skip without a bake / without the extracted Halo 2 maps."""
import json
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import ambient_bank as ab  # noqa: E402
import build_map  # noqa: E402
import h2_ambience as h2a  # noqa: E402
import mp_maps  # noqa: E402
import sfx_areas  # noqa: E402

BS = chr(92)
HOST = "hangemhigh"
ARENAS = ("midship", "lockout", "cyclotron")


def dcbs(clusters=3, version=6):
    """A minimal DCBS: the header (convert_bsp.pack_dcbs layout) and a cluster section at offset 128 with sky 0 and fog / sound env / bg sound -1."""
    head = bytearray(128)
    head[:4] = b"DCBS"
    struct.pack_into("<I", head, 4, version)
    struct.pack_into("<I", head, 12, clusters)
    struct.pack_into("<I", head, 68, 128)
    body = b"".join(struct.pack("<IIIIhhhh8x", 5 * i, 5, 0, 1, 0, -1, -1, -1) for i in range(clusters))
    return bytes(head) + body + b"tail"


def fake_plan(arena, loops=2, details=1):
    loop_rows = [(dict(name=f"t{i}", flags=11, gain_db=-6.0, fade_in=1.0, fade_out=0.5), dict(data=bytes([i + 1]) * 64, rate=11025, samples=128, seconds=1.0, version=f"v{i}")) for i in range(loops)]
    detail_rows = [(dict(snd="s", period_lo=15.0, period_hi=45.0, gain_db=0.0), [dict(data=b"\x07" * 32, size=32, rate=11025, samples=64, channels=1, version="p")]) for _ in range(details)]
    return dict(arena=arena, lsnd="x", max_dist=60.0, loops=loop_rows, details=detail_rows, dropped=[])


class Tables(unittest.TestCase):
    def test_arenas_are_the_hosted_maps(self):
        self.assertLessEqual(set(h2a.BEDS), set(mp_maps.MP_H2_HOSTED))   # Foundation, Colossus, Burial Mounds and Ascension have no bed yet (#541)
        self.assertEqual(h2a.hosted(HOST), list(ARENAS))
        self.assertEqual(h2a.hosted("bloodgulch"), ["zanzibar"])   # Zanzibar (#52); the rest host nothing
        self.assertEqual(h2a.hosted("wizard"), [])
        for lsnd in h2a.BEDS.values():
            self.assertTrue(lsnd.startswith(f"sound{BS}ambience{BS}"))

    def test_tags_clear_every_other_synthetic_range(self):
        self.assertEqual(h2a.H2AMB_TAG_BASE, 0x4F580000)
        for other in (0x4F560000, 0x4F570000, 0x4D440000):   # h2snd voices, vehicle_audio horn, mp_deathvox female
            self.assertGreater(h2a.H2AMB_TAG_BASE, other + 0xFFFF)

    def test_dB_gain(self):
        self.assertAlmostEqual(h2a.db_to_gain(0.0), 1.0)
        self.assertAlmostEqual(h2a.db_to_gain(-6.0), 0.5012, places=3)
        self.assertAlmostEqual(h2a.db_to_gain(-34.0), 0.0200, places=3)


class Bank(unittest.TestCase):
    def build(self):
        bank = dict(blocks=["ambl0"], loops=[dict(tag=1679, block=0, entry=0, rate=9561, flags=0)],
                    lsnds=[dict(tag=0x68E, flags=0, period_scale=1.0, max_dist=0.0, tracks=[dict(loop=0, flags=3, fade_in_ms=3000, fade_out_ms=0, gain=0.36, min_dist=0.0, max_dist=0.0)], details=[])],
                    bsps=[dict(name=HOST, clusters=1, palette=[0], ssce=[], blocks=[0], pas=b"")])
        blocks_json, clips = [], bytearray()
        for arena in ARENAS:
            h2a.add_arena(bank, fake_plan(arena), blocks_json, clips, 7)
        return bank, blocks_json, clips

    def test_rows_round_trip_and_point_at_their_blocks(self):
        bank, blocks_json, clips = self.build()
        back = ab.read_bank(ab.pack_bank(bank))
        self.assertEqual(back["blocks"], ["ambl0", "h2a0", "h2d0", "h2a1", "h2d1", "h2a2", "h2d2"])
        rows = {b["name"]: b for b in back["bsps"]}
        self.assertEqual(set(rows), {HOST, *ARENAS})
        for k, arena in enumerate(ARENAS):
            r = rows[arena]
            self.assertEqual(r["clusters"], 7)
            self.assertEqual(len(r["palette"]), 1)   # mark_clusters names palette entry 0 on every cluster
            lsnd = back["lsnds"][r["palette"][0]]
            self.assertEqual(len(lsnd["tracks"]), 2)
            self.assertEqual(lsnd["tracks"][0]["flags"], 3)   # 11 & 3: fade in at start, fade out at stop (the speaker bits are dropped)
            self.assertEqual(lsnd["tracks"][0]["fade_in_ms"], 1000)
            self.assertEqual([back["blocks"][b] for b in r["blocks"]], [f"h2a{k}", f"h2d{k}"])
            for t in lsnd["tracks"]:   # every loop is in the arena's own loop block
                loop = back["loops"][t["loop"]]
                self.assertEqual(back["blocks"][loop["block"]], f"h2a{k}")
                self.assertGreaterEqual(loop["tag"], h2a.H2AMB_TAG_BASE)
        self.assertEqual(rows[HOST]["blocks"], [0])   # the host's own bed is untouched
        self.assertEqual(back["loops"][0]["tag"], 1679)
        for b in blocks_json:
            self.assertRegex(b["name"], r"^[a-z0-9_]{1,15}$")
            self.assertEqual(len(b["bsps"]), 1)
            self.assertIn(b["bsps"][0], ARENAS)
            self.assertEqual(len({e["tag"] for e in b["entries"] if e.get("loop")}), len([e for e in b["entries"] if e.get("loop")]))   # a loop tag lives once
        self.assertTrue(all(e.get("loop") for b in blocks_json if b["name"].startswith("h2a") for e in b["entries"]))   # sfx_areas refuses a block that mixes loops and one-shots
        self.assertFalse(any(e.get("loop") for b in blocks_json if b["name"].startswith("h2d") for e in b["entries"]))

    def test_a_rerun_replaces_never_doubles(self):
        bank, _, _ = self.build()
        data = ab.pack_bank(bank)
        again = h2a.strip_own(ab.read_bank(data))
        self.assertEqual([b["name"] for b in again["bsps"]], [HOST])
        self.assertEqual(again["blocks"], ["ambl0"])
        self.assertEqual([l["tag"] for l in again["loops"]], [1679])
        self.assertEqual([l["tag"] for l in again["lsnds"]], [0x68E])
        blocks_json, clips = [], bytearray()
        for arena in ARENAS:
            h2a.add_arena(again, fake_plan(arena), blocks_json, clips, 7)
        self.assertEqual(ab.pack_bank(again), data)


class Staged(unittest.TestCase):
    def test_mark_clusters_changes_only_the_two_fields(self):
        raw = dcbs(4)
        out = h2a.mark_clusters(raw)
        self.assertEqual(len(out), len(raw))
        changed = [i for i, (a, b) in enumerate(zip(raw, out)) if a != b]
        self.assertEqual(len(changed), 4 * 4)   # -1 -> 0 on two int16 of each of 4 clusters: 2 bytes each
        for c in range(4):
            sky, fog, env, bg = struct.unpack_from("<hhhh", out, 128 + c * 32 + 16)
            self.assertEqual((sky, fog, env, bg), (0, -1, 0, 0))
        self.assertEqual(out[-4:], b"tail")
        self.assertEqual(h2a.mark_clusters(out), out)   # idempotent
        self.assertEqual(h2a.mark_clusters(dcbs(2, version=7)), h2a.mark_clusters(dcbs(2, version=7)))

    def test_refuses_a_file_that_is_not_a_bsp(self):
        with self.assertRaises(ValueError):
            h2a.mark_clusters(b"NOPE" + bytes(200))
        with self.assertRaises(ValueError):
            h2a.mark_clusters(dcbs(4)[:150])   # the cluster table runs past the end

    def test_cluster_record_matches_the_loader(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("typedef struct { uint32_t first_chunk, chunk_count, first_portal, portal_count; int16_t sky, fog, sound_env, bg_sound; uint32_t pad[2]; } bsp_cluster;", src)
        self.assertEqual(h2a.CLUSTER_BYTES, 32)
        conv = (ROOT / "tools" / "assets" / "convert_h2bsp.py").read_text(encoding="utf-8")
        self.assertIn('struct.pack("<IIIIhhhh8x", cluster_first[ci], nxt - cluster_first[ci], 0, ports[ci], 0, -1, -1, -1)', conv)   # the converter keeps writing -1: the staging marks it

    def test_mark_staged_needs_a_bed(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t:
            host, staged = Path(t) / "host", Path(t) / "staged"
            (staged / "bsp").mkdir(parents=True)
            (staged / "bsp" / "midship.dcb").write_bytes(dcbs(3))
            self.assertFalse(h2a.mark_staged(host, staged, "midship"))   # no report: left as converted
            self.assertEqual((staged / "bsp" / "midship.dcb").read_bytes(), dcbs(3))
            (host / h2a.OUT_DIR).mkdir(parents=True)
            (host / h2a.OUT_DIR / "report.json").write_text(json.dumps({"midship": {}}))
            self.assertTrue(h2a.mark_staged(host, staged, "midship"))
            self.assertEqual((staged / "bsp" / "midship.dcb").read_bytes(), h2a.mark_clusters(dcbs(3)))
            (staged / "bsp" / "lockout.dcb").write_bytes(dcbs(3))
            self.assertFalse(h2a.mark_staged(host, staged, "lockout"))   # the report names midship only


class Wiring(unittest.TestCase):
    def test_step_runs_after_ambient_before_sfx_on_the_host_only(self):
        order = list(build_map.steps(HOST))
        self.assertLess(order.index("ambient"), order.index("h2-ambience"))
        self.assertLess(order.index("h2-ambience"), order.index("sfx"))
        self.assertEqual(build_map.steps(HOST)["h2-ambience"][-2:], ["--map", HOST])
        self.assertNotIn("h2-ambience", build_map.steps("wizard"))   # a host with no Halo 2 map
        self.assertNotIn("h2-ambience", build_map.steps("a10"))   # the campaign: untouched
        self.assertIn("h2-ambience", build_map.SFX_REENCODE_STEPS)   # a quality re-encode reruns ambient, which rewrites ambient.bin: the arenas go back in

    def test_staging_marks_the_clusters(self):
        src = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        body = src[src.index("def stage_mp_hosted(host, dst):"):]
        body = body[:body.index("\ndef ")]
        self.assertIn("h2_ambience.mark_staged(B / host, Path(dst), name)", body)
        self.assertLess(body.index("stage_h2_arena.stage("), body.index("h2_ambience.mark_staged("))

    def test_sfx_areas_gives_the_arenas_the_hosts_blocks(self):
        every = sfx_areas.hosted_areas("v_mp_male", [HOST], HOST)
        self.assertEqual(every, sorted([HOST, *ARENAS, "foundation", "colossus", "ascension"]))   # every hosted map takes the host's blocks, a bed or not
        self.assertIsNone(sfx_areas.hosted_areas("footsteps", None, HOST))   # all areas stays all areas
        self.assertEqual(sfx_areas.hosted_areas("ambl0", [HOST], HOST), [HOST])   # the host's bed stays its own
        self.assertEqual(sfx_areas.hosted_areas("ambd3", [HOST], HOST), [HOST])
        self.assertEqual(sfx_areas.hosted_areas("h2a0", ["midship"], HOST), ["midship"])   # the arena's own blocks name the arena only
        self.assertEqual(sfx_areas.hosted_areas("vehl0", ["wizard"], "wizard"), ["wizard"])   # a host with no Halo 2 map
        src = (ROOT / "tools" / "assets" / "sfx_areas.py").read_text(encoding="utf-8")
        self.assertIn("per_bsp[arena] = set(per_bsp[name])", src)
        self.assertIn("bsps = hosted_areas(b[\"name\"], b.get(\"bsps\"), base.name)", src)

    def test_campaign_runtime_is_not_in_the_change(self):
        # the runtime reads the arena like any BSP: ambient_init(name) finds the bsp row, sfx_enter_area(name) the area. No src/ file is part of F15.n.
        self.assertTrue((ROOT / "src" / "ambient.c").exists())
        self.assertIn('if (!strncmp(rows[i].name, bsp_name, 16))', (ROOT / "src" / "ambient.c").read_text(encoding="utf-8"))


class RealData(unittest.TestCase):
    def test_midship_bed_is_what_the_scenario_names(self):
        import h2map
        path = h2map.find_map("midship.map")
        if path is None:
            self.skipTest("the Halo 2 maps are not extracted")
        mp = h2map.H2Map(path)
        try:
            bed = h2a.read_bed(mp, h2a.BEDS["midship"])
            self.assertEqual([t["name"] for t in bed["tracks"]], ["track1", "roomtone"])
            self.assertEqual([t["gain_db"] for t in bed["tracks"]], [-6.0, -34.0])
            self.assertEqual(len(bed["details"]), 4)
            self.assertEqual(bed["details"][0]["period_lo"], 15.0)
            rate, ch, rows = h2a.read_perms(mp, bed["tracks"][0]["loop"])
            self.assertEqual((rate, ch), (44100, 2))
            self.assertTrue(all(s > 0 for _l, _d, s in rows))
        finally:
            mp.close()

    def test_baked_host_has_the_arenas(self):
        bank = ROOT / "assets_build" / HOST / "sfx" / "ambient.bin"
        report = ROOT / "assets_build" / HOST / "sfx" / "sfx_areas.json"
        side = ROOT / "assets_build" / HOST / "sfx" / h2a.SIDE_FILE
        if not (bank.exists() and report.exists() and side.exists()):
            self.skipTest("hangemhigh is not baked with the Halo 2 ambience")
        back = ab.read_bank(bank.read_bytes())
        rows = {b["name"]: b for b in back["bsps"]}
        areas = json.loads(report.read_text())["report"]["play_blocks"]
        names = {b["name"]: b for b in areas}
        for arena in ARENAS:
            self.assertIn(arena, rows, arena)
            self.assertEqual(len(rows[arena]["palette"]), 1)
            for blk in rows[arena]["blocks"]:
                self.assertIn(arena, names[back["blocks"][blk]]["bsps"])
            self.assertIn(arena, names["v_mp_male"]["bsps"])
            self.assertIn(arena, names["v_mp_female"]["bsps"])
        self.assertEqual(rows[HOST]["blocks"], [0])
        self.assertNotIn("midship", names["ambl0"]["bsps"])


if __name__ == "__main__":
    unittest.main()
