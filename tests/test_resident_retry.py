"""Resident retry (level.c level_resident_ok / level_resident_revert): the structure that keeps a death from reloading the level.

Source checks, not a run: the Dreamcast loader cannot be hosted. They pin the contract the boot depends on: the kill switch, every status 5 site
trying the in-place revert first, what the revert keeps (sound clips, models, textures, the PVR) and what it resets, and the guards that stop
the load from adding second copies of the first person models.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
SFX = (ROOT / "src/sfx.c").read_text(encoding="utf-8", errors="replace")


def body(name, text=LEVEL):
    m = re.search(r"^(?:static )?(?:int|void) " + name + r"\([^)]*\) \{.*?^\}", text, re.M | re.S)
    assert m, name
    return m.group()


class ResidentRetryTests(unittest.TestCase):
    def test_kill_switch_gates_the_decision(self):
        self.assertRegex(LEVEL, r"#ifndef LEVEL_RESIDENT_RETRY\n#define LEVEL_RESIDENT_RETRY [01]\b[^\n]*\n#endif")
        self.assertIn("!LEVEL_RESIDENT_RETRY", body("level_resident_ok"))

    def test_default_is_off_after_the_build_82_boot(self):
        self.assertRegex(LEVEL, r"#define LEVEL_RESIDENT_RETRY 0 ")   # the default after the build 82 boot

    def test_decision_needs_everything_the_revert_keeps(self):
        ok = body("level_resident_ok")
        for needle in ("campaign_mode", "cinema_mode", "checkpoint_valid", "loading_error", "!models", "!textures", "!pak", "!model_pak", "!bsp", "coll_loaded()",
                       "checkpoint.script.bsp != loading_bsp", "pvr_mode_matches"):
            self.assertIn(needle, ok)

    def test_every_status_5_site_tries_the_revert_first(self):
        view = body("level_view")
        sites = re.findall(r"[^\n]*paused=5;break;[^\n]*", view)
        ff = [site for site in sites if "if(ff.retry)" in site]   # FIREFIGHT's RETRY is a fresh run (level_resident_ok needs campaign_mode): no revert
        self.assertEqual(len(ff), 1)
        restart = [site for site in sites if "action==14" in site]   # RESTART LEVEL: checkpoint dropped on purpose, the full status 5 map reset (main_reset_map)
        self.assertEqual(len(restart), 1)
        self.assertIn("checkpoint_valid=0;", restart[0])
        sites = [site for site in sites if site not in ff and site not in restart]
        self.assertEqual(len(sites), 3, "skip, pause menu retry and death timer")
        for site in sites:
            self.assertIn("if(level_resident_ok(video)) goto resident_revert;paused=5;break;", site)

    def test_revert_failure_falls_back_to_status_5(self):
        view = body("level_view")
        tail = view[view.index("resident_revert:"):view.index("cleanup:")]
        self.assertIn("if(level_resident_revert()==0) { paused=0;goto reload_scene; }", tail)
        self.assertIn("paused=5;", tail)

    def test_revert_keeps_clips_and_resets_the_small_tables(self):
        revert = body("level_resident_revert")
        self.assertIn("sfx_silence();", revert)
        for forbidden in ("sfx_shutdown(", "unload_assets(", "menu_pvr_start(", "hud_shutdown(", "unload_models(", "level_pvr_start("):
            self.assertNotIn(forbidden, revert)
        self.assertIn("unload_models_resident();", revert)
        for reset in ("aivox_shutdown", "footstep_free", "matfx_free", "ambient_shutdown", "vehsound_shutdown", "weapon_audio_silence", "rumble_shutdown",
                      "gameplay_clear_actors", "unload_bsp();", "restore_checkpoint() < 0"):
            self.assertIn(reset, revert)
        self.assertLess(revert.index("unload_models_resident();"), revert.index("restore_checkpoint()"))   # the order the full path has: unload, restore, load
        self.assertIn("resident_reload = 1;", revert)

    def test_resident_unload_keeps_models_and_pak(self):
        resident = body("unload_models_resident")
        for kept in ("free_model", "close_anims", "model_pak", "model_index", "graphs", "gun_models", "hand_models", "player_body"):
            self.assertNotIn(kept, resident)
        for gone in ("free(placements)", "static_placement_count = 0", "card_count = 0"):
            self.assertIn(gone, resident)

    def test_reload_does_not_duplicate_first_person_models(self):
        self.assertIn("!((resident_reload || bsp_switch_keep) && gun_models[0])) load_viewmodel(", LEVEL)   # F141: the kept BSP switch keeps them too

    def test_reload_skips_sound_index_and_area(self):
        view = body("level_view")
        self.assertIn("if (!resident_reload) {", view)
        self.assertIn("sfx_up = sfx_init() == 0;", view)
        self.assertIn("if (sfx_up) {", view)
        self.assertEqual(view.count("resident_reload=0;") + view.count("resident_reload = 0;"), 4, "entry, the UPFAIL fallback, after the sound block, cleanup")

    def test_upfail_on_reload_does_the_full_load_before_the_game_shows(self):
        view = body("level_view")
        check = view[view.index("if (resident_reload && prof_upload_fails > resident_base_upfail)"):]
        check = check[:check.index("goto full_start;")]
        for step in ("loading_show_now(", "sfx_shutdown();", "unload_assets();", "hud_shutdown();", "resident_reload = 0;", "resident_fallback_note = 1;"):
            self.assertIn(step, check)
        self.assertLess(view.index("full_start:"), view.index("level_pvr_start(video);"))
        self.assertIn("if (!resident_reload) resident_base_upfail", view)

    def test_hud_sound_tags_follow_the_map_even_when_map_data_is_already_read(self):
        # a10 -> a30: the campaign start read map.bin first, so the tags were never set and the shield sounds went silent
        self.assertIn("if (!map_data()->loaded) LOAD_FILE(\"map.bin\", map_data_load());", LEVEL)
        self.assertIn("if (map_data()->loaded && map_data()->hud_sounds[0] != WPN_NONE)", LEVEL)
        self.assertIn("hud_sound_set_tags(hud_sound_default_tags);", body("level_set_map"))

    def test_every_quick_retry_load_failure_falls_back_to_the_full_load(self):
        # 2026-10-21 boot: a death on the quick retry ended on the title with "Campaign assets unavailable" (level_view returned -1)
        view = body("level_view")
        # F141: the kept BSP switch (bsp_switch_keep) takes the same fallback, with its own reason
        self.assertIn("if (resident_reload || bsp_switch_keep) { resident_why = bsp_switch_keep ? \"the kept switch could not load the level\" : \"the quick retry could not load the level\"; goto resident_fallback; }", view)
        self.assertIn("if (resident_reload || bsp_switch_keep) { resident_why = bsp_switch_keep ? \"collision did not load on the kept switch\" : \"collision did not load on the quick retry\"; goto resident_fallback; }", view)
        self.assertIn("if (resident_reload || bsp_switch_keep) { resident_why = bsp_switch_keep ? \"an actor model did not load on the kept switch\" : \"an actor model did not load on the quick retry\"; goto resident_fallback; }", view)
        block = view[view.index("resident_fallback:"):]
        block = block[:block.index("goto full_start;")]
        for step in ("RETRY: %s: full reload", "sfx_shutdown();", "unload_assets();", "hud_shutdown();", "resident_reload = 0;", "resident_fallback_note = 1;"):
            self.assertIn(step, block)

    def test_sfx_silence_does_not_unload(self):
        silence = body("sfx_silence", SFX)
        self.assertIn("hw_stop_all", silence)
        self.assertNotIn("evict", silence)
        self.assertNotIn("free(", silence)


if __name__ == "__main__":
    unittest.main()
