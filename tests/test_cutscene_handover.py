"""docs/CUTSCENE_CENSUS.md C2: the in-level handover after a10's x20 movie, compiled as a scene of its own from the statements of `cinematic_x20` after `(cinematic_skip_stop)`.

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
        cls.bc = bc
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

    def test_the_movie_is_unchanged(self):
        rows, duration, bsp, report = self.compiler.compile_scene("x20")
        self.assertEqual((len(rows), duration, bsp), (254, 4186, 1))                    # C4 added 10 rows to the 244 of the older build; the handover adds none


if __name__ == "__main__":
    unittest.main()
