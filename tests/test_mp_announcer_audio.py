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

    def test_block_count_is_what_ffmpeg_decodes(self):
        """An Xbox IMA block decodes to 65 samples: the clip fit must use that, or hill_move lands over the AICA counter. PCM counts stay."""
        self.assertEqual(mp_audio.true_samples(66240, 1), 67275)
        self.assertEqual(mp_audio.true_samples(66240, 0), 66240)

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
            self.assertEqual(build_map.steps(name)["audio"][0], "tools/assets/fanfare_audio.py", name)   # F-GRUNT-BIRTHDAY: convert_audio + the skull fanfare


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


# F15.aica (Lead ruling 2026-11-04): the plan read 1448 KB on Sidewinder, the b6 Slayer boot needed 1981 KB of the 1851 KB budget. Fixture = Parity's b6 Slayer boots of every map
# (serial_mp_slayer_m1..m15 + bg_slayer: AICA TIERS T1 + T2 + T3), the cap-2 saving and the one-shots moved last measured on the baked manifests (tools: Junior's reconcile 11-04).
BUDGET_KB = 1851
RULE_KB = 64
SET_KB = {"slayer": 48.0, "king": 77.0, "ctf": 88.1, "oddball": 81.1, "race": 20.6}   # resident per type incl. the rows already in the index, mono 11 kHz (#206: oddball + 2 / 3, 28.3 KB)
TELEPORTER_KB = 7.4
RUNTIME_B6 = {   # map: (demand KB: T1 + T2 + T3 of the boot, Sidewinder + 138 KB of the 3 blocks that did not load; cap-2 saving KB; vehicle one-shots KB moved last)
    "wizard": (1447, 234, 0), "ratrace": (1180, 214, 0), "prisoner": (1490, 234, 0), "hangemhigh": (1546, 234, 0), "chillout": (1599, 234, 0), "carousel": (1660, 234, 0),
    "boardingaction": (1586, 226, 0), "putput": (1400, 234, 0), "longest": (1140, 222, 0), "beavercreek": (1585, 234, 0), "sidewinder": (1981, 250, 112),
    "damnation": (1578, 234, 0), "bloodgulch": (1745, 250, 112),
}


class RuntimeHeadroom(unittest.TestCase):
    def after(self, name):
        demand, save, shots = RUNTIME_B6[name]
        return BUDGET_KB - (demand - save - shots)

    def test_fixture_covers_every_mp_map(self):
        self.assertEqual(set(RUNTIME_B6), set(mp_maps.MP_MAPS))

    def test_b6_failed_only_on_the_two_vehicle_maps(self):   # what the ruling fixes
        short = sorted(n for n, (d, _, _) in RUNTIME_B6.items() if BUDGET_KB - d - SET_KB["ctf"] - TELEPORTER_KB < RULE_KB)
        self.assertEqual(short, ["bloodgulch", "sidewinder"])

    def test_rule_holds_with_the_heaviest_set_and_the_ambience_loaded(self):
        for name in RUNTIME_B6:
            room = self.after(name)
            for kind, kb in SET_KB.items():
                self.assertGreaterEqual(room - kb - TELEPORTER_KB, RULE_KB, f"{name} {kind}")   # ambl0 (T3) is in the demand: 'ambient every map'
        self.assertGreaterEqual(self.after("sidewinder") - SET_KB["ctf"], 143)   # Lead's target (the teleporter 7.4 KB only where the map has one)
        self.assertGreaterEqual(self.after("bloodgulch") - SET_KB["ctf"] - TELEPORTER_KB, 372)

    def test_plan_tracks_the_runtime(self):   # needs a baked, re-planned map; the plan is conservative where a map spawns fewer weapon kinds and 162 KB short on Sidewinder (effects, device and HUD sounds it does not list)
        seen = 0
        for name, (demand, save, shots) in RUNTIME_B6.items():
            path = ROOT / "assets_build" / name / "sfx" / "sfx_areas.json"
            if not path.exists():
                continue
            run = json.loads(path.read_text(encoding="utf-8"))["report"]["runtime"]
            if "mp_weapon_perms" not in json.loads(path.read_text(encoding="utf-8"))["report"]:
                continue   # planned before F15.aica
            seen += 1
            floor = max(v["floor"] for v in run.values()) / 1024
            self.assertGreaterEqual(floor, demand - save - shots - 170, name)
        if not seen:
            self.skipTest("no MP map re-planned with F15.aica")


class WeaponCaps(unittest.TestCase):
    def test_plan_and_level_agree_on_the_cap(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn(f"#define MP_WEAPON_PERMS {sfx_areas.MP_WEAPON_PERMS}u", lv)
        self.assertEqual(sfx_areas.MP_WEAPON_PERMS, 2)
        self.assertEqual(sfx_areas.MP_MAP_NAMES, frozenset(mp_maps.MP_MAPS))

    def test_level_caps_weapon_sounds_in_a_match_only(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#define preload_weapon_sound(t_) (mp_mode ? mp_preload_weapon(t_) : preload_sound(t_))", lv)
        self.assertIn("#define mp_preload_weapon(t_) preload_sound(t_)", lv)   # the campaign ELF: the macro folds to the old call
        block = lv[lv.index("/* These are the effects gameplay can emit."):lv.index("#undef PRELOAD_ONCE")]
        for call in ("preload_weapon_sound(x->fire_sound)", "preload_weapon_sound(x->empty_sound)", "preload_weapon_sound(d->fp_sound[s])", "preload_weapon_sound(t__)"):
            self.assertIn(call, block)
        self.assertNotIn("preload_sound(x->", block)
        self.assertNotIn("preload_sound(d->fp_sound", block)

    def test_vehicle_one_shots_come_last_in_a_match(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        vs = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        hd = (ROOT / "src/vehsound.h").read_text(encoding="utf-8")
        self.assertLess(lv.index("vehsound_defer_shots(mp_mode);"), lv.index("CAMPAIGN vehicle sound first"))
        self.assertLess(lv.index('load_sound_row("variety/chatter");'), lv.index("if (mp_mode && camp_vs_early) {"))
        self.assertIn("vehsound_preload_shots()", lv[lv.index("if (mp_mode && camp_vs_early) {"):][:400])
        self.assertIn("if (!MASKED && !VS_DEFER && !vs_no_vehicles) vs_preload_shots();", vs)   # F-VEH-SND-GATE: a BSP with no vehicle skips the one-shots (a match is never gated)
        self.assertIn("if (!vs_ready || !(MASKED || VS_DEFER)) return 0;", vs)
        self.assertIn("#define VS_DEFER 0", vs)                       # the campaign ELF: the constant
        self.assertIn("#define vehsound_defer_shots(on) ((void)0)", hd)   # ... and no call
        self.assertIn("static int vs_defer_shots;", vs[vs.index("#if defined(DCE_MULTIPLAYER)"):])
        # the flag is cleared where a match ends (a cutscene or a map without vehicles after it keeps its one-shots in place)
        self.assertEqual(lv.count("vehsound_defer_shots(0);"), 1)
        self.assertLess(lv.index("vehsound_defer_shots(0);"), lv.index("mp_mode = 0; mp_leave = 0;"))
        self.assertLess(lv.index("vehsound_defer_shots(0);") + 200, lv.index("mp_mode = 0; mp_leave = 0;") + 400)

    def test_plan_counts_the_match_pins_for_mp_maps_only(self):
        src = (ROOT / "tools/assets/sfx_areas.py").read_text(encoding="utf-8")
        self.assertIn("if name in MP_MAP_NAMES and (root / name / \"weapons.bin\").exists():", src)
        self.assertIn("mp_caps = {t: MP_WEAPON_PERMS for t in full | grenade_tags | weapon_sound_tags(", src)
        self.assertIn("perm_caps = {**mp_caps, **{t: DEVICE_SOUND_PERMS", src)
        self.assertIn("floor_perms.update({t: 0 for t in mp_shots - set(mp_caps)})", src)
        self.assertIn("if name in CAMPAIGN_MAPS or name in MP_MAP_NAMES else {}", src)


if __name__ == "__main__":
    unittest.main()
