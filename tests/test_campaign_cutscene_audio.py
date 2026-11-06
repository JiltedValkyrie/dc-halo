"""tools/assets/campaign_cutscene_audio.py (docs/cutscenes/<map>_in_level_audio.md, docs/archive/audio/AUDIO.md "In-level cutscenes").

The rules on hand rows (no assets), and the a30 audit over the user's built a30 (assets_build/a30 and the retail map through halotags): skipped without them.
Run: python -m unittest tests.test_campaign_cutscene_audio"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))

A30 = ROOT / "assets_build" / "a30"
BUILT = (A30 / "campaign" / "scripts.json").exists() and (A30 / "audio" / "audio_manifest.json").exists() and (A30 / "campaign" / "runtime_audit.json").exists()


def row(name="sound_impulse_start", tick=0, tag=1, streamed=True, source=None, scale=1.0, short="x", perm_gain=1.0):
    return dict(name=name, tick=tick, tag=tag, streamed=streamed, source=source, scale=scale, short=short, perm_gain=perm_gain)


class RuleTests(unittest.TestCase):
    def setUp(self):
        import campaign_cutscene_audio as cca
        self.cca = cca

    def facts(self, gain=0.85, zero=0.0, one=1.0):
        return dict(cls="scripted dialog player", gain=gain, zero_gain=zero, one_gain=one, dist="3-20 wu")

    def test_the_voice_queue_holds_a_line_that_starts_while_another_plays(self):
        rows = [row(tick=0, tag=1, short="first"), row(tick=30, tag=2, short="second"), row(tick=200, tag=3, short="third")]
        self.cca.simulate_queue(rows, {1: 100, 2: 40, 3: 10})
        self.assertEqual([r["port"]["delay"] for r in rows], [0, 70, 0])           # the second waits for the first (ends at 100), the third starts at its own tick
        self.assertEqual(rows[1]["port"]["behind"], "first")
        status, note = self.cca.port_status(rows[1], self.facts(), rows[1]["port"])
        self.assertEqual(status, "DEPARTURE")
        self.assertIn("70 ticks behind first", note)

    def test_a_line_that_starts_after_the_previous_one_is_confirmed(self):
        rows = [row(tick=0, tag=1), row(tick=100, tag=2)]
        self.cca.simulate_queue(rows, {1: 100, 2: 40})
        self.assertEqual([self.cca.port_status(r, self.facts(), r["port"])[0] for r in rows], ["CONFIRMED", "CONFIRMED"])

    def test_a_source_object_is_a_departure_for_a_campaign_event(self):
        r = row(source="cortana")
        r["port"] = dict(delay=0)
        status, note = self.cca.port_status(r, self.facts(), r["port"])
        self.assertEqual(status, "DEPARTURE")
        self.assertIn("head node", note)

    def test_the_sfx_path_does_not_apply_the_clip_gain(self):
        r = row(streamed=False, perm_gain=0.5)
        status, note = self.cca.port_status(r, self.facts(gain=0.5), {})
        self.assertEqual(status, "DEPARTURE")
        self.assertIn("x0.25", note)
        self.assertEqual(self.cca.port_status(row(streamed=False), self.facts(gain=1.0), {})[0], "CONFIRMED")

    def test_screen_effects_are_the_convolution_departure_and_player_effects_are_a_hypothesis(self):
        self.assertEqual(self.cca.port_status(dict(name="cinematic_screen_effect_start"), None, {})[0], "DEPARTURE")
        self.assertIn("F-X1-CONVOLUTION", self.cca.port_status(dict(name="cinematic_screen_effect_set_convolution"), None, {})[1])
        self.assertEqual(self.cca.port_status(dict(name="player_effect_start"), None, {})[0], "HYPOTHESIS")


@unittest.skipUnless(BUILT, "a30 not built (assets_build/a30/campaign, audio)")
class A30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import campaign_cutscene_audio as cca
        cls.cca = cca
        cls.data = cca.build("a30")
        cls.by = {s["script"]: s for s in cls.data["scripts"]}

    def test_every_in_level_cutscene_script_is_audited(self):
        self.assertEqual(set(self.by), {script for _, script in self.cca.IN_LEVEL["a30"]})

    def test_the_opening_plays_two_loops_three_lines_and_one_sound_effect_at_the_script_ticks(self):
        rows = [r for r in self.by["cutscene_intro"]["rows"] if r["name"] in ("sound_looping_start", "sound_impulse_start")]
        self.assertEqual([(r["tick"], r["name"], r["short"]) for r in rows], [
            (0, "sound_looping_start", "a30_insertion_foley"), (0, "sound_looping_start", "a30_insertion_music"),
            (180, "sound_impulse_start", "a30_insert_010_cortana"), (280, "sound_impulse_start", "a30_insert_020_lifeboatpilot"),
            (410, "sound_impulse_start", "a30_insert_030_lifeboatpilot"), (575, "sound_impulse_start", "lifeboat_crash")])
        self.assertFalse(rows[-1]["streamed"])

    def test_no_a30_cutscene_line_has_a_source_object_or_waits_in_the_voice_queue(self):
        for script, s in self.by.items():
            for r in s["rows"]:
                if r["name"] == "sound_impulse_start":
                    self.assertIsNone(r["source"], script)
                    self.assertEqual(r.get("port", {}).get("delay", 0), 0, f"{script} {r['short']}")

    def test_the_voice_scripts_play_eight_lines_each(self):
        for script in ("cutscene_one_rescued_cliff", "cutscene_one_rescued_rubble", "cutscene_one_rescued_river"):
            self.assertEqual(sum(1 for r in self.by[script]["rows"] if r["name"] == "sound_impulse_start"), 8, script)

    def test_no_statement_is_missing_the_opening_screen_filters_are_the_convolution_departure(self):
        # 128f9532: cinematic_screen_effect_start / _set_convolution went MISSING -> DEPARTURE F-X1-CONVOLUTION (Lead ruling 2026-11-04), so nothing is MISSING any more
        missing = {(s["script"], r["name"]) for s in self.data["scripts"] for r in s["rows"] if r["status"] == "MISSING"}
        self.assertEqual(missing, set())
        departed = {(s["script"], r["name"]) for s in self.data["scripts"] for r in s["rows"]
                    if r["status"] == "DEPARTURE" and r["name"] in ("cinematic_screen_effect_start", "cinematic_screen_effect_set_convolution")}
        self.assertEqual(departed, {("cutscene_intro", "cinematic_screen_effect_start"), ("cutscene_intro", "cinematic_screen_effect_set_convolution")})


if __name__ == "__main__":
    unittest.main()
