"""a30 dialogue, music and unit vocals (vehicles spec follow-up F4, docs/archive/audio/AUDIO.md "Dialogue and music on a30").
The build-table tests run anywhere; the data tests read the user's built a30 (assets_build/a30) and skip without it.
Run: python -m unittest tests.test_a30_audio"""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import aivox  # noqa: E402
import build_dialogue  # noqa: E402
import build_map as bm  # noqa: E402

A30 = ROOT / "assets_build" / "a30"
AUDIO = A30 / "audio"
BUILT = (AUDIO / "dialogue_index.bin").exists() and (A30 / "campaign" / "runtime_audit.json").exists()
DISC_MB = 700            # one release disc (docs/archive/campaign/MAPS.md)
A30_AUDIO_LIMIT_MB = 40  # dialog + music + cutscene of a30 at the disc budget (measured 23.5 MB, docs/archive/audio/AUDIO.md)


class BuildTableTests(unittest.TestCase):
    def test_a30_builds_every_audio_category_then_stitches_and_indexes(self):
        table = bm.steps("a30")
        at = table["audio"].index("--map")
        self.assertEqual(table["audio"][at:at + 2], ["--map", "a30"])           # no --categories sfx: music, dialog, cutscene and aivox too (--aivox-rate may follow)
        self.assertNotIn("--categories", table["audio"])
        order = list(table)
        self.assertEqual(order[order.index("audio") + 1:order.index("audio") + 3], ["stitch-music", "dialogue"])
        self.assertLess(order.index("dialogue"), order.index("aivox"))
        self.assertEqual(table["stitch-music"][-2:], ["--map", "a30"])
        self.assertEqual(table["dialogue"][-2:], ["--audio", "assets_build/a30/audio"])

    def test_alpha_maps_stay_sfx_only(self):
        from unittest import mock
        for name in ("d40",):   # every campaign map streams its dialogue since 2026-10-30: d40 out of DIALOGUE_MAPS stands in for a map without
            with mock.patch.object(bm, "DIALOGUE_MAPS", bm.DIALOGUE_MAPS - {name}):
                table = bm.steps(name)
            self.assertEqual(table["audio"][-2:], ["--categories", "sfx"], name)
            self.assertNotIn("stitch-music", table)
            self.assertNotIn("dialogue", table)

    def test_a30_vocals_are_enabled_with_a_larger_bank_cap(self):
        self.assertNotIn("a30", aivox.NO_VOCALS_YET)
        self.assertEqual(aivox.load_plan(None, "a30")["bank_cap_kb"], 500)
        self.assertEqual(aivox.load_plan()["bank_cap_kb"], 416)            # a10 and the default are untouched
        self.assertEqual(aivox.load_plan(None, "a10")["bank_cap_kb"], 416)
        want = {k: v for k, v in aivox.load_plan()["slots"].items() if k not in (96, 101)}   # a30 leaves the friend-died rows out (aivox_plan.json exclude_slots: its budget, docs/archive/audio/AUDIO.md)
        self.assertEqual(aivox.load_plan(None, "a30")["slots"], want)


@unittest.skipUnless(BUILT, "a30 audio not built (build_map.py --map a30 --only audio,stitch-music,dialogue)")
class A30DataTests(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads((AUDIO / "audio_manifest.json").read_text(encoding="utf-8"))
        self.audit = json.loads((A30 / "campaign" / "runtime_audit.json").read_text(encoding="utf-8"))

    def test_every_scripted_sound_and_music_loop_is_playable(self):
        """The index must hold every line and music loop the compiled scripts name (build_map.audio_dependencies does this for a10)."""
        import build_map
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp)
            bm.stage_map("a30", disc)
            report = build_map.audio_dependencies(disc / "a30", set(self.audit["sound_tags"]), set(self.audit["music_tags"]), set())
        self.assertEqual(report["missing_tags"], [])
        self.assertGreater(report["streamed_sound_references"], 100)

    def test_music_and_cutscene_streams_are_whole_versions(self):
        """Xbox music is ~1.3 s chunks (`next permutation index` chains). The runtime picks one index entry per tag, so each entry must be a
        whole stitched version (tools/audio/stitch_music.py), never a chunk."""
        rows = [e for e in self.manifest["entries"] if e["pak"] in ("music", "cutscene")]
        self.assertTrue(rows)
        self.assertTrue(all(e.get("stitched") for e in rows))
        per_tag = {}
        for e in rows:
            per_tag[e["tag"]] = per_tag.get(e["tag"], 0) + 1
        self.assertLessEqual(max(per_tag.values()), 32)                    # the runtime selector's bound (dialogue.c)
        self.assertLess(min(e["samples"] / e["rate"] for e in rows), 25.0)  # sanity: not 1.3 s chunks
        self.assertGreater(min(e["samples"] / e["rate"] for e in rows), 3.0)

    def test_unit_dialog_stays_out_of_the_stream_paks(self):
        classes19 = {e["tag"] for e in self.manifest["entries"] if e["pak"] == "aivox"}
        self.assertGreater(len(classes19), 100)
        streamed = {e["tag"] for e in self.manifest["entries"] if e["pak"] in ("music", "dialog", "cutscene")}
        self.assertFalse(classes19 & streamed)
        self.assertLess((AUDIO / "dialog.bin").stat().st_size, 8 * 1024 * 1024)   # a30's scripted lines: 5.8 MB at the retail 22050 Hz (2.9 MB at 11025 Hz before "Audio quality", 70.8 MB with the vocals at 22050)
        self.assertTrue(all(e["rate"] <= 22050 for e in self.manifest["entries"] if e["pak"] == "dialog"))

    def test_index_matches_the_paks(self):
        blob = (AUDIO / "dialogue_index.bin").read_bytes()
        magic, version, rows, loops, entry, loop = struct.unpack_from("<4s5I", blob)
        self.assertEqual((magic, version, entry, loop), (b"DCDL", 4, 32, 24))   # v4: the OpenCE mouth curves trail the alternates
        sizes = [(AUDIO / f"{n}.bin").stat().st_size for n in build_dialogue.PAKS]
        tail = 24 + rows * entry + loops * loop + loops * 8
        for tag, offset, size, _, _, _, pak, _, _, mouth, mouth_count in struct.iter_unpack("<IIIIHBBHHII", blob[24:24 + rows * 32]):
            self.assertLessEqual(offset + size, sizes[pak & 0x0f], tag)   # bits 4-6: the sound class priority, bit 7: a scripted dialogue class sound (src/dialogue.c)
            self.assertLessEqual(mouth + mouth_count, len(blob) - tail, tag)
        self.assertEqual(loops, 16)                                          # a30_01..07 (level music) and the nine cutscene foley / music loops
        again = build_dialogue.build_index(self.manifest, dict(zip(build_dialogue.PAKS, sizes)))
        self.assertEqual(again, blob, "dialogue_index.bin is stale: python tools/assets/build_dialogue.py --audio assets_build/a30/audio")

    def test_staged_audio_fits_the_disc_and_leaves_the_pc_files_behind(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp)
            bm.stage_map("a30", disc)
            audio = disc / "a30" / "audio"
            names = {p.name for p in audio.iterdir()}
            self.assertEqual(names, {"dialogue_index.bin", "music.bin", "dialog.bin", "cutscene.bin"})
            self.assertFalse((audio / "aivox.bin").exists())                 # class 19 is PC only; the vocals ship as sfx/aivox.bin (DCAV) and play blocks
            self.assertTrue((disc / "a30" / "sfx" / "aivox.bin").exists())
            self.assertFalse((audio / "audio_manifest.json").exists())
            mb = sum(p.stat().st_size for p in audio.iterdir()) / 1048576
            self.assertLess(mb, A30_AUDIO_LIMIT_MB)
            self.assertLess(sum(p.stat().st_size for p in (disc / "a30").rglob("*") if p.is_file()) / 1048576, DISC_MB / 5)

    def test_vocals_fit_the_sound_ram_budget(self):
        data = (A30 / "sfx" / "aivox.bin").read_bytes()
        table = aivox.read_dcav(data)
        self.assertEqual(len(table["voices"]), 8)   # v_sargeant left with the true count (F-AIVOX-TRUE-COUNT): its only a30_b actor, sitting_1, is a 0/0 squad nothing places
        report = json.loads((A30 / "sfx" / "sfx_areas.json").read_text(encoding="utf-8"))["report"]
        per_bsp = {}
        names = {v["name"] for v in table["voices"]}
        for block in report["play_blocks"]:
            if block["name"] in names:
                for bsp in block["bsps"] or []:
                    per_bsp[bsp] = per_bsp.get(bsp, 0) + block["bytes"]
        self.assertTrue(per_bsp and max(per_bsp.values()) <= 500 * 1024, per_bsp)
        self.assertIn(report["runtime_budget_bytes"], (1728 * 1024, 1728 * 1024 + 0x30000 - 0x21100))   # + R2's reclaimed 60 KB once rebaked       # a30 reserves the two dialogue streams (sfx_areas.CAMPAIGN_MAPS)
        self.assertFalse(report["runtime_over_budget"])
        self.assertTrue(all(row["play"] < 1200 * 1024 for row in report["runtime"].values()))   # footsteps, ambience, vehicles, machine loops and vocals: 1.16 MB (a30_a: 1159 KB, of which the machines 95 KB)
        # with the weapons + HUD pinned (sfx_areas.resident_sound_tags) and the sfx quality steps (docs/archive/audio/AUDIO.md "Sound effect quality"): under the budget minus the 96 KB margin
        # R1 true model: the floor (pinned + 1-perm responses, beds, voices, loops) must fit the line; the yield (2nd perms, ambd, chatter, allies) loads lazily and gives way
        self.assertTrue(all(row["floor"] <= report["sfx_quality"]["line_bytes"] and row["floor"] + row["yield"] == row["total"] for row in report["runtime"].values()))


if __name__ == "__main__":
    unittest.main()
