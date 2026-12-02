"""tools/assets/cutscene_audio_audit.py (docs/archive/audio/AUDIO.md "Cutscene audio", docs/CUTSCENE_AUDIO.md).

The audit runs the compiler of build_cinematics.py with hooks; its rows must be the rows campaign/cinematics.bin holds (that is what makes the tables evidence of what the
port plays). The data tests read the user's built a10 (assets_build/a10 and the retail map through halotags) and skip without them.
Run: python -m unittest tests.test_cutscene_audio_audit"""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))

A10 = ROOT / "assets_build" / "a10"
BUILT = (A10 / "campaign" / "cinematics.bin").exists() and (A10 / "campaign" / "scripts.json").exists() and (ROOT / "assets_build" / "audio" / "audio_manifest.json").exists()
AUDIO_OPS = {7, 8, 9, 11, 20, 28}   # build_cinematics SOUND, MUSIC, MUSIC_STOP, SFX, SOUND_STOP, EFFECT


class ClassifyTests(unittest.TestCase):
    """The rules on hand-made rows (no assets)."""

    def setUp(self):
        import cutscene_audio_audit as au
        self.au = au
        self.bc = au.bc

    def row(self, tick, op, arg, aux=255, length=None, source=-1, cls="scripted dialog player", gain=1.0, zero=0.0, one=1.0, distances=()):
        return dict(tick=tick, op=op, arg=arg, aux=aux, values=[float(source), *distances] if op == self.bc.SOUND else [], script="s", node=0, path=f"x\\{arg}", text="(sound_impulse_start x none 1)",
                    len_ticks=length, facts=dict(cls=cls, gain=gain, zero_gain=zero, one_gain=one, dist="3-20 wu"))

    def scene(self, rows, duration=1000):
        return dict(name="t", duration=duration, rows=rows, not_played=[], footsteps=[], animation_sounds=dict(used=0, with_sound=[], with_feet=[]))

    def test_lines_overlap_on_the_four_pooled_streams(self):
        """Piece E (2026-10-22): dialogue.c plays a later line beside the one playing (dialogue_play_over), as OpenCE does; only a fifth sound at once is refused."""
        rows = [self.row(0, self.bc.SOUND, 1, length=100), self.row(60, self.bc.SOUND, 2, length=50), self.row(70, self.bc.SOUND, 3, length=50), self.row(80, self.bc.SOUND, 4, length=50)]
        findings = self.au.classify(self.scene(rows), None, {})
        self.assertEqual([r["status"] for r in rows], ["CONFIRMED"] * 4)
        self.assertEqual((findings["cut"], findings["dropped"]), (0, 0))
        rows.append(self.row(90, self.bc.SOUND, 5, length=50))
        findings = self.au.classify(self.scene(rows), None, {})
        self.assertEqual((rows[4]["status"], findings["dropped"], findings["cut"]), ("DEPARTURE", 1, 0))   # equal priority, no distance: nothing is outranked
        self.assertIn("none of lower priority", rows[4]["notes"][0])

    def test_a_dialogue_line_takes_the_lowest_priority_stream_and_the_loss_is_counted(self):
        loops = [self.row(0, self.bc.MUSIC, 10 + i, cls="music") for i in range(3)]
        for r in loops:
            r["path"] = f"m{r['arg']}"
        foley = self.row(10, self.bc.SOUND, 20, length=500, cls="ambient machinery")
        line = self.row(100, self.bc.SOUND, 21, length=50)                              # scripted dialog player: priority 6
        streams = {10: [500], 11: [500], 12: [500]}
        findings = self.au.classify(self.scene(loops + [foley, line], 2000), None, streams)
        self.assertEqual((foley["status"], line["status"]), ("DEPARTURE", "CONFIRMED"))   # the ambient machinery foley (1) is the lowest of the four
        self.assertEqual((findings["cut"], findings["cut_ticks"], findings["slots"]), (1, 410, 0))

    def test_the_same_sound_again_replaces_itself_in_both(self):
        rows = [self.row(0, self.bc.SOUND, 1, length=100, source=5), self.row(60, self.bc.SOUND, 1, length=100, source=6)]
        findings = self.au.classify(self.scene(rows), None, {})
        self.assertEqual(findings["cut"], 0)                                          # scripted_sound_new stops the previous instance of the same definition
        self.assertEqual([r["attrs"] for r in rows], [{"S"}, {"S"}])

    def test_a_line_past_the_scene_end_is_cut_by_the_port(self):
        rows = [self.row(950, self.bc.SOUND, 1, length=100)]
        findings = self.au.classify(self.scene(rows, 1000), None, {})
        self.assertEqual((rows[0]["status"], findings["past_end"]), ("DEPARTURE", 1))

    def test_scale_zero_is_silent_only_when_the_zero_gain_modifier_is_zero(self):
        silent, audible = self.row(0, self.bc.SOUND, 1, aux=0, length=10, zero=0.0), self.row(100, self.bc.SOUND, 2, aux=0, length=10, zero=1.0)
        self.au.classify(self.scene([silent, audible]), None, {})
        self.assertEqual((silent["status"], audible["status"]), ("DEPARTURE", "DEPARTURE"))
        self.assertIn("silent in OpenCE too", silent["notes"][0])
        self.assertIn("OpenCE plays it", audible["notes"][0])

    def test_a_source_object_with_baked_distances_is_spatialized_by_the_port(self):
        """Piece D (2026-10-22): a row's values 1 and 2 are the snd!'s distances; dialogue_play_at hears it from the camera at the object's head node. Without them it stays centred."""
        spatial, centred = self.row(0, self.bc.SOUND, 1, length=10, source=7, distances=(3.0, 20.0)), self.row(100, self.bc.SOUND, 2, length=10, source=7)
        findings = self.au.classify(self.scene([spatial, centred]), None, {})
        self.assertEqual((spatial["attrs"], centred["attrs"]), (set(), {"S"}))
        self.assertIn("maximum 20 wu", spatial["notes"][0])
        self.assertEqual(findings["unspatialized"], 1)

    def test_the_gain_modifier_is_a_difference_of_the_sound_not_of_the_event(self):
        rows = [self.row(0, self.bc.SOUND, 1, length=10, gain=0.85)]
        self.au.classify(self.scene(rows), None, {})
        self.assertEqual((rows[0]["status"], rows[0]["attrs"]), ("CONFIRMED", {"G"}))

    def test_loops_share_the_pool_and_an_equal_priority_loop_is_refused_when_it_is_full(self):
        rows = [self.row(100 * i, self.bc.MUSIC, 10 + i, cls="music") for i in range(5)]
        for r in rows:
            r["path"] = f"m{r['arg']}"
        streams = {10 + i: [5000] for i in range(5)}
        findings = self.au.classify(self.scene(rows, 9000), None, streams)
        self.assertEqual([r["status"] for r in rows], ["CONFIRMED"] * 4 + ["DEPARTURE"])
        self.assertEqual((findings["slots"], findings["dropped"]), (0, 1))
        dialogue = self.row(450, self.bc.SOUND, 30, length=40)                           # a dialogue line (6) outranks a loop (2): the oldest loop is evicted
        for r in rows:
            r["status"], r["notes"] = "CONFIRMED", []
        findings = self.au.classify(self.scene(rows[:4] + [dialogue], 9000), None, streams)
        self.assertEqual((rows[0]["status"], findings["slots"], findings["slot_ticks_lost"], findings["dropped"]), ("DEPARTURE", 1, 4550, 0))


class IndexGainTests(unittest.TestCase):
    """index_gain_ratios on a hand-made dialogue_index.bin (no assets): a stitched loop (one pak stream, the manifest's chunks at other offsets) is matched by its tag
    when every chunk has one gain; an unapplied gain modifier still shows (ratio 1.0, not the modifier)."""

    def ratios(self, index_rows, manifest_entries):
        import tempfile
        import cutscene_audio_audit as au
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "assets_build" / "audio").mkdir(parents=True)
            blob = struct.pack("<4s5I", b"DCDL", 1, len(index_rows), 0, 32, 0) + b"".join(struct.pack("<IIIIHBBHHII", t, o, 32, 64, 44100, 1, 2, g, 0, 0, 0) for t, o, g in index_rows)
            (Path(d) / "assets_build" / "audio" / "dialogue_index.bin").write_bytes(blob)
            old, au.ROOT = au.ROOT, Path(d)
            try:
                return au.index_gain_ratios("a10", {"entries": [dict(tag=t, offset=o, gain=g) for t, o, g in manifest_entries]})
            finally:
                au.ROOT = old

    def test_stitched_loop_with_the_modifier_applied(self):
        r = self.ratios([(1757, 8032, 128)], [(1757, 0, 1.0), (1757, 29120, 1.0), (1757, 58240, 1.0)])   # x10_foley1: 34 chunks in the manifest, one stream in the pak, gain 0.5 baked
        self.assertAlmostEqual(r[1757], 0.5)

    def test_unapplied_modifier_still_flagged(self):
        r = self.ratios([(1757, 8032, 256), (5, 0, 256)], [(1757, 0, 1.0), (1757, 29120, 1.0), (5, 0, 1.0)])   # the index kept the permutation gain only: ratio 1.0, the audit's 0.5 modifier is not applied
        self.assertAlmostEqual(r[1757], 1.0)
        self.assertAlmostEqual(r[5], 1.0)

    def test_mixed_chunk_gains_take_no_fallback(self):
        r = self.ratios([(9, 4096, 128)], [(9, 0, 1.0), (9, 100, 0.8)])   # no one permutation gain to divide by: no ratio, the row stays unmatched (flagged)
        self.assertNotIn(9, r)


@unittest.skipUnless(BUILT, "a10 not built (assets_build/a10/campaign, assets_build/audio)")
class A10Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import cutscene_audio_audit as au
        cls.au = au
        cls.data, _ = au.analyze("a10")

    def shipped(self):
        data = (A10 / "campaign" / "cinematics.bin").read_bytes()
        scene_count = struct.unpack_from("<I", data, 8)[0]
        scenes = [struct.unpack_from("<4I", data, 24 + 16 * i) for i in range(scene_count)]
        at = 24 + 16 * scene_count
        row = struct.Struct("<4I8f")
        return [[(r[0], r[1], r[2], r[3]) for r in (row.unpack_from(data, at + row.size * i) for i in range(first, first + count)) if r[1] in AUDIO_OPS]
                for first, count, _, _ in scenes]

    def test_the_audit_rows_are_the_rows_of_cinematics_bin(self):
        """Same compiler, same inputs: every audio row of the shipped scene is in the audit and the audit has nothing else but rows the scene's end drops."""
        shipped = self.shipped()
        self.assertEqual(len(shipped), len(self.data["scenes"]))
        for scene, expected in zip(self.data["scenes"], shipped):
            mine = sorted((r["tick"], r["op"], r["arg"], r["aux"]) for r in scene["rows"] if r["tick"] <= scene["duration"] and r["op"] in AUDIO_OPS)
            self.assertEqual(mine, sorted(expected), scene["name"])

    def test_every_row_names_the_script_and_the_opence_call(self):
        for scene in self.data["scenes"]:
            for r in scene["rows"]:
                if r["op"] in (self.au.bc.SOUND, self.au.bc.MUSIC, self.au.bc.MUSIC_STOP, self.au.bc.EFFECT):
                    self.assertTrue(r["text"].startswith("(sound_") or r["text"].startswith("(effect_new"), r["text"])
                    self.assertIn(r["status"], ("CONFIRMED", "DEPARTURE", "HYPOTHESIS"))

    def test_the_gain_modifier_is_baked_into_the_dialogue_index(self):
        """Piece A (2026-10-22): build_dialogue multiplies the snd!'s gain modifier into the entry gain; the audit finds no row left whose index gain differs from it."""
        for name, summary in self.data["summary"].items():
            self.assertNotIn("gain_modifier_rows", summary, name)
        rows = [r for s in self.data["scenes"] for r in s["rows"] if r["op"] in (self.au.bc.SOUND, self.au.bc.MUSIC) and r.get("facts") and r["facts"]["gain"] != 1.0]
        self.assertTrue(rows)
        self.assertTrue(all(r["facts"]["gain_applied"] for r in rows))

    def test_the_port_ducks_under_dialogue(self):
        """Piece B (2026-10-22): the index marks the dialogue class sounds (pak bit 7) and dialogue.c ducks every other stream; no scene has unducked sound under dialogue."""
        for name, summary in self.data["summary"].items():
            self.assertNotIn("unducked_ticks", summary, name)
        self.assertTrue(all(s["ducking"]["applied"] for s in self.data["scenes"]))

    def test_every_source_object_row_carries_the_distances_the_port_hears_it_with(self):
        """Piece D (2026-10-22): the compiler bakes the snd!'s minimum and maximum distance into each SOUND row with a source object (71 rows: the x20 handover line also merged into x20, scripted dialog player 3 to 20 wu); the
        shipped cinematics.bin must hold the same values (rebuild with build_map.py --map a10 --only campaign-runtime,cinematics when this fails)."""
        for name, summary in self.data["summary"].items():
            # 19b9298a (F-CINE-MOUTH-SPEAKER): a `none` speaker line keeps its row with maximum distance 0 so the actor's mouth moves and the line stays unspatialized (build_cinematics.py mouth_only): x20 has one
            self.assertEqual(summary.get("unspatialized", 0), 1 if name == "x20" else 0, name)
        rows = [r for s in self.data["scenes"] for r in s["rows"] if r["op"] == self.au.bc.SOUND and r["values"] and r["values"][0] >= 0]
        self.assertEqual(len(rows), 72)   # 0326010: x20 carries the x20_handover Keyes line too (tick 4186 + 65); 19b9298a: + the one mouth-only none-speaker row (was 71)
        mouth_only = [r for r in rows if r["values"][1:3] == [0.0, 0.0]]
        self.assertEqual(len(mouth_only), 1)
        self.assertTrue(all(r["values"][1:3] == [3.0, 20.0] for r in rows if r not in mouth_only))
        data = (A10 / "campaign" / "cinematics.bin").read_bytes()
        scene_count = struct.unpack_from("<I", data, 8)[0]
        at = 24 + 16 * scene_count
        row = struct.Struct("<4I8f")
        shipped = [r for r in (row.unpack_from(data, at + row.size * i) for i in range((len(data) - at) // row.size)) if r[1] == 7 and r[4] >= 0]
        self.assertTrue(shipped and all(r[5:7] in ((3.0, 20.0), (0.0, 0.0)) for r in shipped), "rebuild the campaign data: the shipped SOUND rows have no distances")   # (0, 0): the mouth-only none-speaker rows
        self.assertEqual(sum(r[5:7] == (0.0, 0.0) for r in shipped), 1)

    def test_the_scenes_show_the_bsps_whose_ambience_the_port_plays(self):
        """Piece D2 (2026-10-22): level.c cinematic_ambience_enter runs the ambient bank of every BSP a scene shows; the BSPs and what they hold come from the shipped bank."""
        bsps = {s["name"]: [(a["bsp"], a["ssce"]) for a in s["ambience"]] for s in self.data["scenes"]}
        self.assertEqual(bsps["x10"], [("a10_space", 0), ("a10b", 16), ("x10hangar", 36), ("a10a", 20)])   # 185ca1b (FEATURE_GAPS Looping sfx G1): scenery with an lsnd attachment counts as a sound emitter, +5 loops in each
        self.assertEqual(bsps["x20"], [("a10b", 16)])
        self.assertEqual(bsps["x30"], [("a10g", 4), ("a10_space", 0)])   # G1 again: a10g's 4 attachment emitters
        self.assertTrue(all(a["resident"] > 0 for s in self.data["scenes"] for a in s["ambience"] if a["bsp"] != "a10_space"))

    def test_the_pooled_streams_lose_nothing_in_a_scene(self):
        """Piece E (2026-10-22): four pooled streams (dialogue.c); the peak of x10 / x20 / x30 is 4, so no line is cut, no loop evicted, none refused, and the index carries the class priorities."""
        for name, summary in self.data["summary"].items():
            for key in ("cut", "cut_ticks", "slots", "slot_ticks_lost", "dropped", "priority_rows"):
                self.assertNotIn(key, summary, name)
        self.assertTrue(all(s["streams"]["peak"] <= 4 for s in self.data["scenes"]))

    def test_the_port_plays_the_recorded_bipeds_footsteps(self):
        """Piece C (2026-10-22): level.c cinematic_footsteps replays the foot frames of every recorded-biped path through footstep.c; only a biped OpenCE gives no footsteps
        tag (the captain) stays silent, and every model with a foot in OpenCE has one in the shipped footsteps.bin."""
        for name, summary in self.data["summary"].items():
            self.assertNotIn("silent_foot_events", summary, name)
        x10 = next(s for s in self.data["scenes"] if s["name"] == "x10")
        steps = sum(len(f["events"]) for f in x10["footsteps"])
        self.assertEqual(steps, 554)   # johnson's walk is in the alert clip family since unit_set_seat (568 before: 60 -> 46 steps)
        self.assertEqual(sum(len(f["events"]) for f in x10["footsteps"] if f["opence_foot"] and f["port_foot"]), 541)
        self.assertEqual({f["object"] for f in x10["footsteps"] if f["events"] and not f["opence_foot"]}, {"keyes_x10"})

    def test_the_scene_counts_the_doc_quotes(self):
        counts = {s["name"]: (sum(1 for r in s["rows"] if r["op"] == self.au.bc.SOUND), sum(1 for r in s["rows"] if r["op"] == self.au.bc.MUSIC),
                              sum(1 for r in s["rows"] if r["op"] == self.au.bc.EFFECT)) for s in self.data["scenes"]}
        self.assertEqual(counts, {"x10": (42, 7, 1), "x20": (40, 4, 5), "x30": (16, 5, 30), "x20_handover": (1, 0, 0)})
        x10 = next(s for s in self.data["scenes"] if s["name"] == "x10")
        self.assertEqual(len(x10["not_played"]), 6)                                    # hangar_2: the sgt05 lines of the other three difficulties (game_difficulty_get_real 0, 2, 3)
        self.assertEqual({n["script"] for n in x10["not_played"]}, {"hangar_2"})


if __name__ == "__main__":
    unittest.main()
