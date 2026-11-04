"""F15.ann: the MULTIPLAYER announcer lines are baked (Parity b6 boots: ODDBALL / KING / RACE sets had 3 / 6 / 2 lines NOT resident).
The 36 clips under sound\\dialog\\multiplayer1\\ went to the dialog pak (0 bytes on an MP map) and are stereo (SFX_ENTRY_UNPLAYABLE); so is
sound\\sfx\\ui\\teleporter_activate. tools/assets/mp_audio.py (build_map.py steps() of the MP maps only; convert_audio.py untouched) puts them in the sfx pak, mono;
tools/assets/sfx_areas.py pins every row of every type's set, and stops the bake when a row has no matg reference. The data test skips without a rebaked MP map."""
import json
import re
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map  # noqa: E402
import mp_audio  # noqa: E402
import mp_maps  # noqa: E402
import sfx_areas  # noqa: E402

BS = chr(92)
ANN = f"sound{BS}dialog{BS}multiplayer1{BS}"
TELE = f"sound{BS}sfx{BS}ui{BS}teleporter_activate"


def stand_in():
    def category(name, sound_class=None):
        return "dialog" if name.lower().startswith(f"sound{BS}dialog{BS}") else "sfx"

    def pak_channels(pak, source_channels, enc):
        return source_channels
    return types.SimpleNamespace(category=category, pak_channels=pak_channels)


class Wrapper(unittest.TestCase):
    def test_announcer_goes_to_sfx_mono_and_the_rest_is_unchanged(self):
        cm = stand_in()
        undo = mp_audio.patch_audio(cm)
        for name in (ANN + "game_over", ANN.upper() + "OddBall", ANN + "play_ball", TELE):
            kind = cm.category(name)
            self.assertEqual(kind, "sfx", name)
            self.assertEqual(cm.pak_channels(kind, 2, {}), 1, name)
        other = f"sound{BS}dialog{BS}c10{BS}line"   # campaign dialogue stays in its pak
        self.assertEqual(cm.category(other), "dialog")
        self.assertEqual(cm.pak_channels("dialog", 2, {}), 2)
        stereo = f"sound{BS}sfx{BS}ui{BS}some_other_stereo"   # an unrelated stereo sfx keeps its channels (and stays unplayable as today)
        self.assertEqual(cm.category(stereo), "sfx")
        self.assertEqual(cm.pak_channels("sfx", 2, {}), 2)
        undo()
        self.assertEqual(cm.category(ANN + "game_over"), "dialog")
        self.assertEqual(cm.pak_channels("sfx", 2, {}), 2)

    def test_real_module_round_trip_and_untouched_source(self):
        import convert_audio as ca
        before = (ca.category, ca.pak_channels)
        undo = mp_audio.patch_audio(ca)
        self.assertEqual(ca.category(ANN + "race", 50), "sfx")
        self.assertEqual(ca.pak_channels(ca.category(TELE, 50), 2, ca.DEFAULT_ENCODING), 1)
        self.assertEqual(ca.category(f"sound{BS}dialog{BS}c10{BS}x", 44), "dialog")
        undo()
        self.assertEqual((ca.category, ca.pak_channels), before)
        text = (ROOT / "tools/audio/convert_audio.py").read_text(encoding="utf-8")
        for word in ("multiplayer1", "mp_audio", "MONO_SFX", "mono-sfx"):
            self.assertNotIn(word, text)


class BakeSteps(unittest.TestCase):
    def test_every_mp_map_uses_the_wrapper(self):
        for name in mp_maps.MP_MAPS:
            audio = build_map.steps(name)["audio"]
            self.assertEqual(audio[0], "tools/assets/mp_audio.py", name)
            self.assertEqual(audio[1:], ["--map", name, "--categories", "sfx,aivox"], name)

    def test_campaign_tables_are_untouched(self):
        for name in build_map.BUILDABLE:
            if name in mp_maps.MP_MAPS:
                continue
            for step, argv in build_map.steps(name).items():
                self.assertFalse(any("mp_audio" in a for a in argv), f"{name} {step}")
            self.assertEqual(build_map.steps(name)["audio"][0], "tools/audio/convert_audio.py", name)


class Pins(unittest.TestCase):
    def level_sets(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = src[src.index("static void mp_level_sounds_load(void) {"):]
        body = body[:body.index("\n}\n")]
        sets = {}
        for name, rows in re.findall(r"(set_\w+)\[\] = \{([^}]*)\}", body):
            sets[name] = tuple(int(x) for x in rows.split(","))
        return sets, body

    def test_every_row_level_c_makes_resident_is_pinned(self):
        sets, _ = self.level_sets()
        self.assertGreaterEqual(len(sets), 7, "king, king_team, ctf, oddball, oddball_team, race, race_team")
        for name, rows in sets.items():
            for row in rows:
                self.assertIn(row, sfx_areas.MP_PINNED_SOUNDS, f"{name} row {row}")
        for row in (29, 31, 27):
            self.assertIn(row, sfx_areas.MP_PINNED_SOUNDS)

    def test_slayer_lines_are_pinned(self):
        for row in (1, 14, 15, 16, 17, 18, 21, 35):
            self.assertIn(row, sfx_areas.MP_PINNED_SOUNDS)
        self.assertEqual(sfx_areas.MP_PINNED_SOUNDS, tuple(sorted(set(sfx_areas.MP_PINNED_SOUNDS))))

    def test_a_missing_row_stops_the_bake(self):
        every = {row: 1000 + row for row in sfx_areas.MP_PINNED_SOUNDS}
        self.assertEqual(sfx_areas.mp_missing_pins(every), [])
        self.assertEqual(sfx_areas.mp_missing_pins({}), [], "a solo scenario pins nothing")
        short = dict(every)
        del short[19]
        self.assertEqual(sfx_areas.mp_missing_pins(short), [19])
        src = (ROOT / "tools/assets/sfx_areas.py").read_text(encoding="utf-8")
        self.assertIn("if mp_missing_pins(mp_pins):", src)
        self.assertIn("MP announcer rows with no matg sound reference", src)
        self.assertIn("is in no sfx group: the match would play it silent", src)   # a row with a matg tag but no packed clip: sys.exit as before

    def test_the_plan_counts_the_heaviest_set_and_a_stereo_pin_fails(self):
        self.assertEqual(sfx_areas.mp_heaviest_set({"king": 77.0, "ctf": 88.1, "race": 20.6, "oddball": 52.8, "slayer": 48.0}), "ctf")
        self.assertEqual(sfx_areas.mp_heaviest_set({"b": 1, "a": 1}), "a")
        src = (ROOT / "tools/assets/sfx_areas.py").read_text(encoding="utf-8")
        self.assertIn("resident_tags.update(mp_pins[row] for row in MP_MODE_SOUNDS[heaviest])", src)
        self.assertIn("is unplayable (stereo or over the AICA counter)", src)

    def test_pins_resolve_for_a_multiplayer_scenario_only(self):
        from types import SimpleNamespace as NS

        def ref(index):
            return NS(cls="snd!", tag=NS(index=index))

        def fake(kind):
            scn = NS(node={"type": kind})
            matg = NS(node={"multiplayer information": [{"sounds": [{"sound": ref(1000 + r)} for r in range(43)]}]})
            return NS(by_id={7: scn}, scenario_id=7, find=lambda cls: [matg] if cls == "matg" else [])

        got = sfx_areas.mp_hud_sound_tags(fake(1))
        self.assertEqual(sorted(got), list(sfx_areas.MP_PINNED_SOUNDS))
        self.assertEqual(sfx_areas.mp_hud_sound_tags(fake(0)), {})


class Baked(unittest.TestCase):
    """assets_build/<map>/audio/audio_manifest.json of a rebaked MP map: the announcer is in the sfx pak, mono, 11025 Hz; the teleporter mono."""
    def test_announcer_is_mono_in_the_sfx_pak(self):
        seen = 0
        for name in mp_maps.MP_MAPS:
            path = ROOT / "assets_build" / name / "audio" / "audio_manifest.json"
            if not path.exists():
                continue
            entries = json.loads(path.read_text(encoding="utf-8"))["entries"]
            ann = [e for e in entries if e["sound"].lower().startswith(ANN)]
            if not ann:
                continue   # baked before F15.ann
            seen += 1
            self.assertEqual(len(ann), 36, name)
            self.assertEqual({(e["pak"], e["channels"], e["rate"]) for e in ann}, {("sfx", 1, 11025)}, name)
            self.assertTrue(all(e["samples"] <= 65534 for e in ann), name)
            self.assertEqual({e["channels"] for e in entries if e["sound"].lower() == TELE}, {1}, name)
        if not seen:
            self.skipTest("no MP map rebaked with mp_audio.py")

    def test_campaign_manifests_have_no_announcer(self):
        for name in build_map.BUILDABLE:
            if name in mp_maps.MP_MAPS:
                continue
            path = ROOT / "assets_build" / (("audio" if name == "a10" else name + "/audio")) / "audio_manifest.json"
            if path.exists():
                self.assertFalse([e for e in json.loads(path.read_text(encoding="utf-8"))["entries"] if e["pak"] == "sfx" and e["sound"].lower().startswith(ANN)], name)


if __name__ == "__main__":
    unittest.main()
