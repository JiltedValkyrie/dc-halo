"""F-CINE-MUSIC-WAKE: the cutscene music scripts play inline in the scene and the campaign VM skips their top level wake (it ran after the scene, so the loop started in the level).
F-CINE-MOUTH-SPEAKER: a dialogue line whose script source is `none` gets the speaker its tag suffix names when exactly one such actor is in the scene (ADDITION, not a10)."""
import importlib
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_cinematics as bc   # noqa: E402

MUSIC = {"b30": ("ledge_music", "extraction_music"), "b40": ("extraction_music",), "c10": ("extraction_music",), "d20": ("captain_music", "fall_music"),
         "d40": ("insertion_music", "bridge_music_1")}
CHIEF = "characters" + chr(92) + "cyborg" + chr(92) + "cyborg"
MONITOR = "characters" + chr(92) + "monitor" + chr(92) + "monitor"
CORTANA = "characters" + chr(92) + "cortana" + chr(92) + "halo_enhanced" + chr(92) + "halo_enhanced"


class WakeLists(unittest.TestCase):
    def test_music_scripts_inline_and_not_woken_by_the_vm(self):
        for name, scripts in MUSIC.items():
            mod = importlib.import_module("campaign_maps." + name)
            for script in scripts:
                self.assertTrue(script.startswith(tuple(mod.CINEMATIC_WAKE_INLINE)), (name, script))
                self.assertIn(script, mod.CINEMATIC_WAKE_VM_SKIP, (name, script))

    def test_other_maps_keep_their_vm_wakes(self):
        for name in ("a10", "a30", "a50", "c20", "c40"):
            mod = importlib.import_module("campaign_maps." + name)
            self.assertEqual(tuple(getattr(mod, "CINEMATIC_WAKE_VM_SKIP", ())), (), name)


class MusicCarry(unittest.TestCase):
    def test_only_d20_and_a10_carry(self):
        carry = {}
        for name in ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"):
            carry[name] = tuple(getattr(importlib.import_module("campaign_maps." + name), "CINEMATIC_MUSIC_CARRY", ()))
        self.assertEqual(("d20_captain_music", "d20_fall_music"), carry.pop("d20"))
        self.assertEqual(("x10_music04", "x20_music_4"), carry.pop("a10"))   # Scholar 2026-11-05: the only x10 / x20 / x30 cues that outlast their scene
        self.assertEqual({}, {k: v for k, v in carry.items() if v})

    def test_music_carry_by_sound_name(self):
        c = object.__new__(bc.Compiler)
        c.map_name = "d20"
        c.music_path = lambda tag: {1: "sound" + chr(92) + "sinomatixx_music" + chr(92) + "d20_fall_music", 2: "sound" + chr(92) + "sinomatixx_music" + chr(92) + "d20_other"}[tag]
        self.assertTrue(c.music_carry(1))
        self.assertFalse(c.music_carry(2))
        c.map_name = "d40"
        self.assertFalse(c.music_carry(1))


def compiler(map_name, paths, templates, models, exists):
    c = object.__new__(bc.Compiler)
    c.map_name = map_name
    c.dialogue_paths = paths
    c.templates = {i: (tag, [], 0) for i, tag in templates.items()}
    c.model_names = models
    c.active_models = {}
    c.exists = set(exists)
    return c


class NoneSpeaker(unittest.TestCase):
    PATHS = {1: "sound" + chr(92) + "dialog" + chr(92) + "d40" + chr(92) + "d40_insert_030_chief", 2: "sound" + chr(92) + "dialog" + chr(92) + "d40" + chr(92) + "d40_insert_020_cortana",
             3: "sound" + chr(92) + "dialog" + chr(92) + "c20" + chr(92) + "c20_310_monitor"}
    MODELS = {10: CHIEF, 11: MONITOR, 12: CORTANA}

    def test_one_chief_is_the_speaker(self):
        c = compiler("d40", self.PATHS, {5: 10, 6: 10}, self.MODELS, {5})
        self.assertEqual(c.none_speaker(1), 5)

    def test_two_chiefs_or_none_stay_mouthless(self):
        self.assertEqual(compiler("d40", self.PATHS, {5: 10, 6: 10}, self.MODELS, {5, 6}).none_speaker(1), -1)
        self.assertEqual(compiler("d40", self.PATHS, {7: 11}, self.MODELS, {7}).none_speaker(1), -1)

    def test_cortana_has_no_rule(self):
        self.assertEqual(compiler("d40", self.PATHS, {8: 12}, self.MODELS, {8}).none_speaker(2), -1)

    def test_monitor_line(self):
        self.assertEqual(compiler("c20", self.PATHS, {7: 11}, self.MODELS, {7}).none_speaker(3), 7)

    def test_a10_gets_the_speaker_too(self):   # her order 2026-11-05: a10 gets the fixes
        self.assertEqual(compiler("a10", self.PATHS, {5: 10}, self.MODELS, {5}).none_speaker(1), 5)

    def test_unknown_tag(self):
        self.assertEqual(compiler("d40", self.PATHS, {5: 10}, self.MODELS, {5}).none_speaker(99), -1)


if __name__ == "__main__":
    unittest.main()
