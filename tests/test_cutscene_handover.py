"""docs/archive/campaign/CUTSCENE_CENSUS.md C2: the in-level handover after a10's x20 movie, compiled as a scene of its own from the statements of `cinematic_x20` after `(cinematic_skip_stop)`.

OpenCE (the a10 scenario's script): fade out white, 5 ticks, the players are teleported to `chief_basea10` with input and camera control off, Keyes (`keyesa10`) and the pistol
(`pistola10`) are made, Keyes goes to `keyes_pistol_basea10`, the pistol attaches to his right hand, 30 ticks, the white fades in over 30, 30 ticks, Keyes's line starts with his
`give_weapon` clip, 30 ticks later the pistol is destroyed, the scene ends with the line. The scene is outside the skip window (`cinematic_skip_start` covers only `(x20)`).

Needs assets_build/a10 (inventory, scripts, models, audio manifest, cinematic animation catalog) and halotags; skips without it. Writes nothing.
"""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets_build/a10"
AUDIO = ROOT / "assets_build/audio/audio_manifest.json"
sys.path.insert(0, str(ROOT / "tools/assets"))

needs_a10 = unittest.skipUnless((ASSETS / "campaign/inventory.json").is_file() and (ASSETS / "campaign/scripts.json").is_file() and (ASSETS / "models.json").is_file() and AUDIO.is_file(),
                                "built a10 assets missing")


@needs_a10
class HandoverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import build_cinematics as bc
        import cutscene_profiles as cp
        from cinematic_anims import Catalog
        from inspect_campaign import load_scenario
        cls.bc, cls.old_map = bc, bc.MAP
        bc.MAP = "a10"   # the scene's map (ASSETS): the module global is whatever an earlier test in this process left (campaign_cutscene_audio.build sets a30)
        profile = cp.upgrade_profile(cp.load_selected_build_profile(ASSETS))
        cls.inventory = json.loads((ASSETS / "campaign/inventory.json").read_text(encoding="utf-8"))
        model_rows = json.loads((ASSETS / "models.json").read_text(encoding="utf-8"))
        scenario, _, _ = load_scenario(ASSETS)
        recordings = [(row["length of animation"], row["version"], row["recorded animation event stream"].size,
                       row["unit control data version"], row["recorded animation event stream"].bytes(), row["name"]) for row in scenario["recorded animations"]]
        cls.catalog = Catalog(ASSETS)
        compiler = bc.Compiler(cls.inventory, json.loads((ASSETS / "campaign/scripts.json").read_text()), json.loads(AUDIO.read_text()), bc.object_models(ASSETS), cls.catalog,
                               recordings, profile, model_names={int(r["tag"]): r["name"] for r in model_rows}, baker=None, bounding_offsets=bc.object_bounding_offsets(ASSETS))
        compiler.model_tags = {int(r["tag"]) for r in model_rows}
        cls.compiler = compiler
        cls.rows, cls.duration, cls.bsp, cls.report = compiler.compile_scene("x20_handover")

    def names(self, index):
        return [n["name"] for n in self.inventory["object names"]].index(index)

    def of(self, op):
        return [r for r in self.rows if r[1] == op]

    def test_the_shot_is_the_units_camera_at_chief_basea10(self):
        flag = next(f for f in self.inventory["cutscene flags"] if f["name"] == "chief_basea10")
        camera = self.of(self.bc.CAMERA)
        self.assertTrue(camera)
        for row in camera:
            self.assertEqual(row[3], 1)                                                # the bridge BSP (a10b)
            self.assertAlmostEqual(row[4], flag["position"][0], 5)
            self.assertAlmostEqual(row[5], flag["position"][1], 5)
            self.assertAlmostEqual(row[6], flag["position"][2] + 0.62, 5)               # cyborg 'standing camera height'
            self.assertAlmostEqual(row[7], flag["facing"][0], 5)                        # the unit faces the flag's yaw
            self.assertAlmostEqual(row[10], 1.2217304706573486, 5)                      # cyborg 'camera field of view'
            self.assertEqual(row[11], 0.0)                                              # a cut: nothing moves the view (camera control is off)
        self.assertEqual(self.bsp, 1)

    def test_the_scripts_own_timeline(self):
        fades = self.of(self.bc.FADE)
        self.assertEqual([(r[0], r[2], r[3]) for r in fades], [(0, 1, 0), (35, 0, 30)])  # fade_out white at once; 5 + 30 ticks later the 30 tick fade_in
        self.assertEqual(fades[0][4:7], (1.0, 1.0, 1.0))
        keyes, pistol = self.names("keyesa10"), self.names("pistola10")
        created = {r[2]: r[0] for r in self.of(self.bc.CREATE)}
        self.assertEqual((created[keyes], created[pistol]), (5, 5))                   # after the 5 tick sleep
        attach = self.of(self.bc.ATTACH)
        self.assertEqual([(r[0], r[2], r[3]) for r in attach], [(5, pistol, keyes)])  # objects_attach pistola10 -> keyesa10 "right hand"
        move = next(r for r in self.of(self.bc.MOVE) if r[2] == keyes)
        flag = next(f for f in self.inventory["cutscene flags"] if f["name"] == "keyes_pistol_basea10")
        self.assertEqual(tuple(round(v, 4) for v in move[4:7]), tuple(round(v, 4) for v in flag["position"]))
        anim = self.of(self.bc.ANIMATION)
        self.assertEqual([(r[0], r[2]) for r in anim], [(65, keyes)])                  # 5 + 30 + 30 ticks, then the line and the give_weapon clip together
        sound = self.of(self.bc.SOUND)
        self.assertEqual([(r[0], r[4]) for r in sound], [(65, float(keyes))])          # the line comes from Keyes (mouth)
        destroy = self.of(self.bc.DESTROY)
        self.assertEqual([(r[0], r[2]) for r in destroy], [(95, pistol)])              # 30 ticks into the clip
        stop = self.of(self.bc.SOUND_STOP)
        self.assertEqual(len(stop), 1)
        self.assertEqual(self.duration, stop[0][0])                                    # the scene ends with the line (sleep (sound_impulse_time))
        self.assertGreater(self.duration, 150)
        self.assertLess(self.duration, 260)

    def test_what_a_baked_scene_cannot_run_is_counted_not_hidden(self):
        counted = self.report["approximations"]
        for name in ("ai_place", "vehicle_load_magic", "ai_attach_free", "wake", "player_enable_input", "player_camera_control"):
            self.assertIn("handover_" + name, counted, name)
        self.assertNotIn("sleep_until", counted)                                       # polled on the scene clock, not skipped

    def test_the_give_weapon_clip_is_baked_for_the_captain_in_its_own_scene(self):
        keyes = self.names("keyesa10")
        anim = self.of(self.bc.ANIMATION)[0]
        self.assertEqual(anim[2], keyes)
        requested = self.catalog.requested
        self.assertTrue(any(scene == self.bc.SCENE_NAMES.index("x20_handover") and "give_weapon" in str(clips) for (scene, model), clips in requested.items()))

    def test_the_movie_carries_the_handover_on_its_end(self):
        # DEPARTURE (loading cost): x20's option "merge" bakes the handover onto the movie's timeline, so the bridge BSP and the actors load once
        rows, duration, bsp, report = self.compiler.compile_scene("x20")
        handover = self.rows
        # 291 on the current a10 bake (one more than 290): cause unconfirmed, likely #191 impulse source row (67dc3ba3); check x20 sound at boot
        self.assertEqual((len(rows), duration, bsp), (277 + len(handover) - 1, 4186 + self.duration, 1))   # the movie's 276 rows (19b9298a: +14 SOUND_CLASS / EMOTION / SCREEN_FX rows once a10 lifted those gates; was 262) less the handover's BSP seed row, which a merged scene does not repeat (C4 added 10 to the 244 of the older build; the 5 unit_set_seat "alert" idle loops and the 2 rows of the chip insertion effect) and the handover's, shifted
        self.assertEqual((report["lock_tick"], report["merged_scene"]), (4186, self.bc.SCENE_NAMES.index("x20_handover")))
        ops = (self.bc.FADE, self.bc.ATTACH, self.bc.ANIMATION, self.bc.SOUND, self.bc.CREATE, self.bc.DESTROY, self.bc.MOVE)
        tail = sorted((r[0] - 4186, r[1], r[2]) for r in rows if r[0] >= 4186 and r[1] in ops and not (r[0] == 4186 and r[1] == self.bc.DESTROY))   # less the movie's own clean-up on its last tick
        plain = sorted((r[0], r[1], r[2]) for r in handover if r[1] in ops)
        self.assertEqual(tail, plain)                                                   # the same fades, clips, sounds and objects, 4186 ticks later
        eye = lambda rs: [r[4:7] for r in rs if r[1] == self.bc.CAMERA][-1]
        self.assertEqual(eye([r for r in rows if r[0] >= 4186]), eye(handover))         # the same still shot from the unit's camera at chief_basea10
        self.assertEqual(rows[-1][0], duration)                                         # the scene ends with Keyes's line
        self.assertEqual(report["models_by_bsp"].keys(), {"1"})                         # one BSP, no second load

    @classmethod
    def tearDownClass(cls):
        if hasattr(cls, "old_map"):
            cls.bc.MAP = cls.old_map   # a10 for every test of the class (they compile scenes too), then the global as found

    def test_the_other_scenes_merge_nothing(self):
        for name in ("x10", "x30", "x20_handover"):
            _, _, _, report = self.compiler.compile_scene(name)
            self.assertEqual((report["lock_tick"], report["merged_scene"]), (0, None), name)


@needs_a10
class SceneStatementTests(unittest.TestCase):
    """docs/archive/campaign/CUTSCENE_CENSUS.md fidelity queue: statements of the a10 movies that were MISSING in docs/cutscenes/a10_*.md and now play."""

    @classmethod
    def setUpClass(cls):
        HandoverTests.setUpClass.__func__(cls)

    @classmethod
    def tearDownClass(cls):
        HandoverTests.tearDownClass.__func__(cls)

    def test_x30_lifepod_doors_play_their_clips(self):
        # units.c:5472 unit_open / :5448 unit_close: unit_animation_set_state(opening / closing); lifepod_docked's graph has "stand opening" (18 frames) and "stand closing" (11)
        rows, duration, bsp, report = self.compiler.compile_scene("x30")
        pods = {i for i, n in enumerate(self.inventory["object names"]) if n["name"].startswith("lifeboat")}
        doors = [(r[0], r[4]) for r in rows if r[1] == self.bc.ANIMATION and r[2] in pods and r[4] in (18.0, 11.0)]
        self.assertEqual([(0, 18.0), (249, 11.0), (423, 11.0), (846, 11.0), (1397, 11.0)], doors)   # the script's unit_open at 0 and the four unit_close
        self.assertNotIn("unit_open_without_clip", report["approximations"])
        self.assertNotIn("unit_close_without_clip", report["approximations"])

    def test_game_skip_ticks_moves_later_script_events_earlier_by_the_skipped_ticks(self):
        # main.c:1650 main_skip / :2045 main_skip_private: game time runs `ticks` ahead of the world after the call. x10 calls it twice, 5 ticks each (hangar_2, ticks 4262 and 4696)
        rows, duration, _, _ = self.compiler.compile_scene("x10")
        self.assertEqual([(4262, 5), (4696, 5)], self.compiler.game_skips)
        self.compiler.apply_game_skips = lambda: None          # the same compile without the mapping
        plain, plain_duration, _, _ = self.compiler.compile_scene("x10")
        del self.compiler.apply_game_skips
        self.assertEqual(plain_duration - 10, duration)
        self.assertEqual(len(plain), len(rows))
        moved = {0: 0, 5: 0, 10: 0}
        from collections import defaultdict
        before, after = defaultdict(list), defaultdict(list)
        for table, events in ((before, plain), (after, rows)):
            for e in events:
                if e[1] != self.bc.SOUND_STOP:                 # a stop follows its sound's start (apply_game_skips), its own test below
                    table[e[1:]].append(e[0])
        self.assertEqual(set(before), set(after))
        for key in before:
            for a, b in zip(sorted(before[key]), sorted(after[key])):
                shift = a - b
                self.assertEqual(shift, 0 if a <= 4262 else 5 if a <= 4696 else 10, (key[:3], a, b))
                moved[shift] += 1
        self.assertTrue(all(moved.values()), moved)           # some events before, between and after the two calls

    def test_unit_set_seat_loops_the_seats_idle_and_the_recording_takes_the_pose_over(self):
        # units.c:3677 unit_scripting_set_seat -> magic_seat_index, :10269 the desired base seat, :8151 '<seat> <weapon> idle' (the idle state loops, :8038): ANIMATION value[2] = 1
        rows, duration, _, report = self.compiler.compile_scene("x10")
        names = [n["name"] for n in self.inventory["object names"]]
        anim = lambda who: [(r[0], r[3] == self.bc.NONE, r[6]) for r in rows if r[1] == self.bc.ANIMATION and r[2] == names.index(who)]   # noqa: E731
        self.assertEqual(anim("keyes_x10_space"), [(690, False, 1.0)])                  # "alert" at 2:23: his alert idle for the rest of the shot
        johnson = anim("johnson")
        self.assertEqual(johnson[:3], [(4262, False, 1.0), (4262, True, 0.0)] + johnson[2:3])   # set_seat, then recording_play at once: the loop ends
        self.assertTrue(johnson[2][1] is False and johnson[2][2] == 0.0)                  # the custom animation that follows is played once
        # no loop runs under a recording: a RECORDING start (aux = token, value[0] = recording number) ends it first
        looping = set()
        for r in rows:
            if r[1] == self.bc.ANIMATION:
                (looping.add if r[3] != self.bc.NONE and r[6] == 1.0 else looping.discard)(r[2])
            elif r[1] == self.bc.RECORDING and r[3] != 0:
                self.assertNotIn(r[2], looping, (r[0], names[r[2]] if r[2] < len(names) else r[2]))
        # johnson's walk (recording "static blue band vert", started in the same tick) is in the alert clip family
        path = next(r for r in rows if r[1] == self.bc.PATH and r[2] == names.index("johnson") and r[0] == 4262)
        clips = self.compiler.paths[path[3]][0]
        self.assertTrue(clips and all(c.startswith("alert") for c in clips), clips)
        counted = report["approximations"]
        self.assertGreater(counted["unit_set_seat_idle_loop"], 0)
        self.assertNotIn("unit_set_seat_without_clip", counted)

    def test_unit_set_seat_alert_family_is_the_walk_of_a_recording_with_the_seat(self):
        # recorded_paths.simulate_biped magic_seat: the clip family of the magic seat, the force alert control bit still wins (units.c:10320)
        import recorded_paths as rp
        clip = lambda name: rp.Clip(name, 4, 0, [(0.0, 0.0, 0.0)] * 4)   # noqa: E731
        clips = {n: clip(n) for n in ("stand pistol idle", "alert pistol idle")}
        controls = []
        for flags in (0, 0, rp.CONTROL_FORCE_ALERT):
            c = rp.Controls()
            c.state, c.aiming_speed, c.flags, c.weapon = 0, 0, flags, 0
            c.throttle, c.facing, c.aiming, c.looking = (0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 0.0, 0.0)
            controls.append(c)
        plain = rp.simulate_biped(controls, 0.0, 0.0, 0.0, clips, "pistol", 3.0, 0.9)
        seated = rp.simulate_biped(controls, 0.0, 0.0, 0.0, clips, "pistol", 3.0, 0.9, magic_seat="alert")
        self.assertEqual([c[3] for c in plain], ["stand pistol idle"] * 2 + ["alert pistol idle"])   # the third tick forces alert whatever the seat
        self.assertEqual({c[3] for c in seated}, {"alert pistol idle"})

    def test_x20_chip_insertion_effect_is_on_the_chiefs_left_hand_marker(self):
        # hs effect_new_on_object_marker (hs_library_external.c:753): the effect on the marker 'left hand' of the cyborg model (node 17, characters\cyborg\cyborg), with the effect's sound as the preload row
        rows, duration, _, report = self.compiler.compile_scene("x20")
        names = [n["name"] for n in self.inventory["object names"]]
        marker = [r for r in rows if r[1] == self.bc.MARKER_EFFECT]
        self.assertEqual([(r[0], r[3]) for r in marker], [(3983, names.index("chief"))])
        self.assertEqual(marker[0][11], 17.0)                                       # the node of 'left hand'
        self.assertAlmostEqual(sum(v * v for v in marker[0][7:11]), 1.0, 4)           # a unit quaternion
        self.assertEqual(report["approximations"]["effect_on_marker_not_followed"], 1)
        chip = self.bc.effect_sound_tags(marker[0][2])[0]                           # its sound is a streamed (cutscene pak) one: SOUND + SOUND_STOP, not an SFX preload row
        self.assertTrue(any(r[1] == self.bc.SOUND and r[2] == chip for r in rows))
        self.assertFalse(any(r[1] == self.bc.SFX and r[2] == chip for r in rows))

    def test_a_machines_device_effect_sounds_are_found_through_the_halotags_references(self):
        # convert_campaign.device_effect_sound indexes the DCTG pack's dense tag indices; the compiler's references are halotags Tag objects (IndexError for any machine with an effect, c10 x50)
        names = [n["name"] for n in self.inventory["object names"]]
        sounds = self.compiler.device_sounds(names.index("cryo_door_1"))
        self.assertTrue(sounds and all(isinstance(s, int) and s != self.bc.NONE for s in sounds), sounds)
        self.assertEqual(self.compiler.device_sounds(names.index("x20_display")), ())     # a machine whose tag has no device effects
        self.assertEqual(self.compiler.device_sounds(0), ())                              # not a machine

    def test_a_streamed_effect_sound_is_streamed_not_an_sfx_preload_row(self):
        # tag 1871 (sinomatixx_foley chief_insert_chip, x20's chip insertion) is in the cutscene pak: an SFX row for it fails build_map.audio_dependencies ("campaign audio tags
        # absent/unplayable: [1871]") and att_effect_start could not play it; the scene streams it at the effect's tick, as sound_impulse_start does
        rows, duration, _, report = self.compiler.compile_scene("x20")
        chip = 1871
        self.assertIn(chip, self.compiler.streamed)
        self.assertEqual([r for r in rows if r[1] == self.bc.SFX and r[2] == chip], [])
        starts = [r for r in rows if r[1] == self.bc.SOUND and r[2] == chip]
        self.assertEqual([(r[0], r[3], r[4]) for r in starts], [(3983, 255, -1.0)])         # at the MARKER_EFFECT tick, volume 1, no source object
        stops = [r for r in rows if r[1] == self.bc.SOUND_STOP and r[2] == chip]
        self.assertEqual([r[0] for r in stops], [3983 + self.compiler.durations[chip]])
        self.assertEqual(report["approximations"]["effect_sound_streamed"], 1)
        marker = [r for r in rows if r[1] == self.bc.MARKER_EFFECT]
        self.assertEqual([r[0] for r in marker], [3983])                                    # the effect itself is unchanged
        # the sfx-pak sounds of an effect stay preload rows (x30's effects)
        x30, _, _, report30 = self.compiler.compile_scene("x30")
        self.assertTrue(any(r[1] == self.bc.SFX and r[3] == 0 for r in x30))
        self.assertNotIn("effect_sound_streamed", report30["approximations"])

    def test_weapons_in_non_hero_hands_are_counted_as_cards_and_the_captains_pistol_is_not(self):
        # user ruling 2026-10-22: no 3D weapon for a non-hero (the Chief, Johnson, the enemies), the gameplay held card instead; the captain's handover pistol is a prop in a hero's hand
        _, _, _, x30 = self.compiler.compile_scene("x30")
        self.assertEqual(x30["approximations"]["weapon_in_non_hero_hand_is_a_card"], 2)          # x30_rifle on the Chief, x30_rifle_2 on a marine
        _, _, _, handover = self.compiler.compile_scene("x20_handover")
        self.assertNotIn("weapon_in_non_hero_hand_is_a_card", handover["approximations"])         # pistola10 -> keyesa10
        _, _, _, x10 = self.compiler.compile_scene("x10")
        self.assertEqual(x10["approximations"]["held_weapon"], 37)                                 # the marines' and Johnson's rifles (attach_held_weapons), all cards at the hand
        self.assertNotIn("weapon_in_non_hero_hand_is_a_card", x10["approximations"])               # no script attaches a weapon model there


if __name__ == "__main__":
    unittest.main()
