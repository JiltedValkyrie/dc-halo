"""M4 player death in src/level.c: the 92 game tick revert clock (host C test of src/death_timer.h) and the wiring of the OpenCE death.

level.c needs KOS and the PVR, so the clock is a pure header run on the host and the glue is asserted on the source text (what a host
harness cannot call). The body, the s-kill row and the no-slide rule run over the real a10 cyborg graph in tests/test_actor_death.py
(chief_body_tests); the camera itself is tests/deadcam_test.c.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def level_source():
    return (ROOT / "src/level.c").read_text(encoding="utf8")


def function(source, name, static=True):
    match = re.search(r"^" + ("static " if static else "") + r"[^\n;]*\b" + re.escape(name) + r"\([^\n]*\) \{.*?^\}", source, re.M | re.S)
    assert match, name
    return match.group()


class DeathTimerHost(unittest.TestCase):
    def test_clock(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "death_timer_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/death_timer_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)


class PlayerDeathWiring(unittest.TestCase):
    def test_the_real_seconds_retry_timer_is_gone(self):
        source = level_source()
        self.assertNotRegex(source, r"\bdeath_timer\s*[+=]")
        self.assertNotRegex(source, r"static float death_timer")
        self.assertNotIn("92.0f/30.0f", source)
        loop = source[source.index("main.c:2213 main_lost_map_private / main_death_timer_expired"):]
        self.assertIn("death_timer_start(&death_clock,gameplay.tick)", loop[:1200])
        self.assertIn("death_timer_expired(&death_clock,gameplay.tick,!pause_active)", loop[:1200])
        self.assertIn("if(level_resident_ok(video)) goto resident_revert;paused=5;break; }", loop[:1800])   # the revert: status 5 (the quick in place retry first when LEVEL_RESIDENT_RETRY allows it)

    def test_a_revert_without_a_checkpoint_resets_the_map(self):
        source = level_source()
        campaign = function(source, "level_campaign", static=False)
        branch = campaign[campaign.index("if(status==5)"):]
        self.assertIn("restore_checkpoint()<0", branch[:200])
        self.assertIn("campaign_begin_state(retry_difficulty)<0", branch[:600])   # never a no-op (#393 6e07784c campaign_arena_regrow() before it, 400 -> 600)

    def test_the_world_keeps_running_while_dead_but_autosave_does_not(self):
        source = level_source()
        loop = source[source.index("main.c:2213 main_lost_map_private / main_death_timer_expired"):]
        window = loop[:6400]   # (F-START-POINT-OPENING ef84bbe added the quiet opening block, window 3400 -> 4400; F15 the MULTIPLAYER tick block, 4400 -> 4800) the FIREFIGHT tick block (firefight_tick, leave, retry) sits between campaign_step and campaign_events
        self.assertIn("PROFILE_JOB(FP_SCRIPT, campaign_step(dt,cam))", window)
        self.assertIn("PROFILE_JOB(FP_SCRIPT, transition=campaign_events(dt))", window)
        self.assertIn("if(!gameplay.player.dead && !map_lost) autosave_frame(dt);", window)
        # campaign_step is no longer in an else branch of the death test
        before = window[:window.index("campaign_step(dt,cam)")]
        self.assertNotRegex(before.rstrip()[-40:], r"else\s*\{$")
        self.assertIn("gameplay.player.dead", function(source, "save_checkpoint"))   # and a checkpoint is refused while dead

    def test_a_death_and_a_revert_end_the_checkpoint_request(self):
        # OpenCE main.c:937 main_lost_map (called by players.c:5281 when every player is dead) and main_revert_map / main_reset_map / main_skip_cinematic all clear saving_map: a request
        # in progress does not survive the death, and none outlives the revert (the restored script sits after its game_save). The host half is test_campaign_integration.
        source = level_source()
        died = function(source, "player_died")
        self.assertIn("autosave_cancel(&autosave);campaign.saving=0;", died)
        self.assertIn("autosave_init(&autosave);campaign.saving=0;", function(source, "restore_checkpoint"))
        self.assertIn("autosave_init(&autosave);campaign.saving=0;", function(source, "campaign_begin_state"))

    def test_the_killing_blow_detaches_the_view_and_starts_the_death(self):
        source = level_source()
        event = function(source, "combat_event")
        self.assertIn("kind==GP_EVENT_PLAYER_DEAD", event)
        self.assertIn("player_died(pos)", event)
        died = function(source, "player_died")
        for needle in ("p->damage_flash = 0.0f", "rumble_clear()", "death_timer_start(&death_clock, gameplay.tick)",
                       "deadcam_start(&dead_cam, &dead_cam_seed,", "body_start(bm, CORPSE_NO_ACTOR, 1,", "GP_PART_GUT, 0, 0,",
                       "gameplay_damage_side(dir, yaw)", "p->hit_source"):
            self.assertIn(needle, died)
        self.assertIn("camera-only dead camera", died)   # the logged departure when the body cannot be used
        # the dead camera is driven by the REAL frame dt, the focus is the pelvis centre of the body, the trace is the level's
        frame = function(source, "dead_camera_frame")
        self.assertIn("deadcam_update(&dead_cam, dt, at, world_trace, NULL, &dead_view)", frame)
        self.assertIn("-0.02f", frame)
        self.assertIn("model_node_bind(m, 0, &bind)", frame)
        self.assertIn("if(campaign_mode) { dead_camera_frame(dt); script_dead_camera_frame(dt); }", source)   # the player's dead camera, then camera_set_dead's

    def test_a_dead_player_is_in_no_volume_and_triggers_no_transition(self):
        source = level_source()
        # players.c:821 unit_index NONE, hs_players (hs_library_external.c:187-208): the campaign sees no player while dead
        self.assertIn("campaign.player_absent=gameplay.player.dead;", function(source, "campaign_step"))
        events = function(source, "campaign_events")
        gate = events[:events.index("if(e.type==CAMP_MOVIE) return 3;")]
        self.assertIn("gameplay.player.dead && (e.type==CAMP_MOVIE || e.type==CAMP_BSP || e.type==CAMP_WIN || e.type==CAMP_TELEPORT)) return 0;", gate)
        campaign = (ROOT / "src/campaign.c").read_text(encoding="utf8")
        self.assertIn("!c->player_absent && campaign_contains(c->volumes+p->arg,c->position)", campaign)   # CAMP_P_VOLUME
        self.assertIn("c->player_absent || !campaign_contains(c->volumes+s->volume,c->position)", campaign)   # the BSP switch volumes
        self.assertIn("if (c->player_absent) return 0.0f;", campaign)   # the can-see predicates
        # a level_view that loads with a dead player starts the death again (the unload dropped the body, the camera and the clock)
        view = function(source, "level_view", static=False)
        entry = view[view.index("if(gameplay.player.dead) {"):][:900]
        self.assertIn("player_died(feet)", entry)
        self.assertLess(view.index("player_died(feet)"), view.index("loading_show(\"Loading sound index\""))

    def test_a_death_in_the_air_lands_the_body(self):
        died = function(level_source(), "player_died")
        self.assertIn("coll_ground(body_pos, 8.0f)", died)
        self.assertIn("body_start(bm, CORPSE_NO_ACTOR, 1, body_pos,", died)
        self.assertLess(died.index("coll_ground(body_pos"), died.index("body_start("))

    def test_the_first_person_weapon_and_the_hud_are_detached(self):
        source = level_source()
        view = function(source, "draw_viewmodel")
        self.assertIn("gameplay.player.dead", view)
        effects = function(source, "draw_weapon_effects")
        self.assertIn("f.visible = (!campaign_mode || !gameplay.player.dead) && !(campaign_mode && scam.on && scam.have);", effects)   # hud_game.c: panels, nav, indicators hide; messages stay
        hud = (ROOT / "src/hud_game.c").read_text(encoding="utf8")
        self.assertIn("if (!f->visible || (f->hide & HUD_PIECE_ALL)) { if (!messages_early) draw_messages(now); return; }", hud)   # MSGFIRST: drawn at the head of the list when hud_game_messages_first ran
        self.assertIn("unit_state.dead = f->dead;", hud)

    def test_the_documented_removals(self):
        source = level_source()
        self.assertFalse(re.search(r"hud_text\([^;]*YOU DIED", source))   # the text is only named in the comments that document its removal
        self.assertIsNone(re.search(r"hud_text\([^;]*RETRYING", source))
        self.assertIn("damage_flash>0 && !gameplay.player.dead) rect(0,0,640,480", source)   # no red rect for the killing blow

    def test_every_revert_and_revive_ends_the_death_state(self):
        source = level_source()
        for name in ("restore_checkpoint", "campaign_begin_state", "unload_models"):
            self.assertIn("player_death_reset()", function(source, name), name)
        self.assertNotIn("level_set_god_mode", source)   # the settings GOD MODE path is gone (her ruling 2026-10-28)
        view = source[source.index("cleanup:"):][:200]
        self.assertIn("player_death_reset()", view)
        reset = function(source, "player_death_reset")
        for needle in ("death_timer_reset(&death_clock)", "deadcam_done(&dead_cam)", "dead_view_on = 0", "corpse_find_player(&corpse_pool)"):
            self.assertIn(needle, reset)

    def test_render_swaps_in_the_dead_view(self):
        render = function(level_source(), "render")
        self.assertIn("dead_view_on && campaign_mode", render)
        self.assertIn("&dead_view : NULL;", render)   # the player's dead camera is one of the two views the swap draws (the other is camera_set_dead's sdead_view)
        self.assertIn("memcpy(cam,dv->eye,sizeof(cam));", render)
        self.assertIn("camera_roll=shz_atan2f(", render)   # the eased up vector is carried as set_camera's roll
        self.assertIn("render_world();", render)
        self.assertIn("set_camera();", render)

    def test_the_body_loader_contract(self):
        source = level_source()
        loader = function(source, "player_body_load")
        self.assertIn('named_tag("edom", PLAYER_BODY_NAME)', loader)
        self.assertIn('named_tag("rtna", PLAYER_BODY_NAME)', loader)
        self.assertIn("load_anims_graph(m, mtag, gtag)", loader)          # the rig map of the model's row, the graph by NAME (not load_anims: 1911)
        self.assertNotIn("load_anims(m, mtag)", loader)
        self.assertIn("ANIM_DAMAGE_KEY | gtag", loader)                   # no DCDA row (an Alpha map baked before it): no graph read at all
        self.assertIn("camera-only dead camera", loader)
        self.assertIn("m->hero = 1", loader)
        self.assertIn("!models[j].shared_mesh", loader)                    # the placed Chief's mesh is shared, not loaded twice
        # resident with the BSP, justified in the comment above it
        self.assertIn("RESIDENCY (decided here): with the BSP", source)
        self.assertIn("player_body_load(pakf, table, mcount)", function(source, "load_models"))
        self.assertIn("player_body = -1", function(source, "unload_models"))
        self.assertIn("load_anims_graph(m, key, UINT32_MAX)", source)
        # the corpse of the player resolves to the body model, not the first model of the Chief's tag
        self.assertIn("c->is_player && player_body>=0", function(source, "sync_actor_models"))
        self.assertIn("player_body >= 0", function(source, "animated_model"))

    def test_fire_overlay_wiring(self):
        source = level_source()
        self.assertIn("actor_fire_start(i,&gameplay.actors[i])", function(source, "combat_event"))
        self.assertIn("actor_fire_advance(slot, a, m, animator_tick + delta)", function(source, "actor_animate"))
        self.assertIn("actor_fire[slot].active = 0", function(source, "actor_death_start"))
        self.assertIn("actor_fire[slot].active = 0", function(source, "actor_set_thresholds"))
        self.assertIn("memset(actor_fire, 0, sizeof(actor_fire))", function(source, "actor_death_reset"))
        self.assertIn("fire->active ? fire->clip : -1", function(source, "pose_actor"))
        draw = function(source, "draw_models")
        self.assertIn("actor_fire[pl->actor]", draw)
        self.assertIn("free(graphs[i].fire_blob)", function(source, "unload_models"))
        graph = function(source, "load_graph_read")   # F141: load_graph times load_graph_read
        self.assertIn("ANIM_FIRE_KEY | antr_tag", graph)
        self.assertIn("g->fire_blob = NULL;", graph)
        # the pose order is base -> fire -> soft ping -> blend
        layers = function(source, "pose_layers")
        self.assertLess(layers.index("anim_orient_overlay(set, l->fire_anim"), layers.index("anim_orient_overlay(set, l->overlay_anim"))
        self.assertLess(layers.index("anim_orient_overlay(set, l->overlay_anim"), layers.index("anim_orient_blend"))
        self.assertNotIn("Not started yet", source)


if __name__ == "__main__":
    unittest.main()
