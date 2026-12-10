"""FIREFIGHT piece A (docs/archive/firefight/FIREFIGHT.md): the host tests of the arena and the in-memory campaign, and the source pins that keep the departure label, the
hosted wiring and the agreement of the menu, README and CONTROLS. The arena itself runs in level.c and is booted by the user."""
import os
import sys
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings  # noqa: E402  (D2: source() is the English view of a hooked file)


def read(path):
    return lang_strings.source(ROOT / path) if path in ("src/level.c", "src/hud_game.c") else (ROOT / path).read_text(encoding="utf-8")


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class FirefightHost(unittest.TestCase):
    def run_c(self, sources, extra=()):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            inc = sh4zam_include()   # firefight.h / firefight_waves.h use SH4ZAM (9c cleanup); every host build gets its headers
            if inc and str(inc) not in extra:
                extra = ("-I", str(inc), *extra)
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), *extra, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True, env=dict(os.environ, DCE_ARENAS_DIR=str(ROOT / "tools/assets/outpost_arenas"), TEMP=directory, TMP=directory))   # OUTPOST M2: the arena tests read the contract pieces' files
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return result.stdout

    def test_arena(self):
        self.assertIn("firefight_test: ok", self.run_c(["tests/firefight_test.c"]))

    def test_sh4zam_cleanup(self):
        """9c: the FIREFIGHT math moved to SH4ZAM gives the old results (the pre-cleanup bodies as *_ref), zero vectors included."""
        if not sh4zam_include():
            self.skipTest("needs third_party/SH4DER-PVR/third_party/sh4zam")
        self.assertIn("sh4zam_firefight_test: ok", self.run_c(["tests/sh4zam_firefight_test.c"]))
        for path in ("src/firefight.h", "src/firefight_waves.h", "src/firefight_tp.h", "src/firefight_allies.h", "src/firefight_revive.h"):
            text = read(path)
            for libm in ("cosf", "sinf", "atan2f", "sqrtf"):
                self.assertIsNone(re.search(r"(?<![\w])" + libm + r"\(", text), path + ": " + libm)   # libm, not shz_

    def test_campaign_synth(self):
        inc = sh4zam_include()
        if not inc:
            self.skipTest("needs SH4ZAM")
        sw = inc.parent / "source/sw/shz_xmtrx_sw.c"
        self.assertIn("campaign_synth_test: ok", self.run_c(["tests/campaign_synth_test.c", "src/campaign.c"], ["-I", str(inc), str(sw)]))


class FirefightPins(unittest.TestCase):
    def test_departure_label(self):
        for path in ("src/firefight.h", "docs/archive/firefight/FIREFIGHT.md"):
            if (ROOT / path).exists():
                self.assertIn("DEPARTURE, not OpenCE", read(path), path)
        self.assertIn("not in the original Halo", read("docs/GAME_GUIDE.md"))
        self.assertIn("DEPARTURE, not in OpenCE", read("docs/CONTROLS.md"))
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("DEPARTURE, not OpenCE", read("docs/archive/ui/MENU_LAYOUT.md"))
        self.assertIn("Waves of Flood or Covenant in an arena.", read("src/menu_draw.c"))   # MENU_WORDING.md G3 MAIN: FIREFIGHT

    def test_menu_wiring(self):
        menu_h = read("src/menu.h")
        self.assertIn("#define FIREFIGHT_MODE 1", menu_h)
        self.assertIn("#define MAIN_ROWS (5 + FIREFIGHT_MODE)", menu_h)   # DISCOGRAPHY is the row after FIREFIGHT
        self.assertIn("m->launch_level = 9;", read("src/menu.c"))
        main_c = read("src/main.c")
        self.assertIn("level_firefight(&menu.controls,&menu.video,", main_c)
        self.assertIn("if(!keep_audio) audio_shutdown();", main_c)   # the title stream is shut down: the campaign's sound runs
        self.assertIn('"OUTPOST FIREFIGHT"', read("src/menu_draw.c"))

    def test_hosted_wiring(self):
        level = read("src/level.c")
        for needle in ("if (firefight_mode && !ff_world.bsp) return load_assets_firefight(name);", "coll_set_analytic(1);", "coll_set_extra(firefight_extra_trace);",
                       "if (firefight_mode) pcount = ff_scenery + firefight_ring_rows(table, mcount, rows + (size_t)ff_scenery * PL_ROW_BYTES);", "campaign_synth(&campaign, &start, FF_SPAWN_ROWS)",
                       "firefight_draw(0);", "firefight_draw(1);", "ff_props_update(&ff_world, cam[0], cam[1])) firefight_props_sync();", "coll_set_analytic(0);",
                       "!weapon_has(&weapon,k) && !firefight_mode"):
            self.assertIn(needle, level, needle)
        self.assertIn("int coll_loaded(void) { return nodes != NULL || analytic_on; }", read("src/collision.c"))
        self.assertIn("int campaign_synth(campaign_t *c", read("src/campaign.h"))

    def test_no_save_and_no_settings(self):
        level = read("src/level.c")
        start = level.index("int level_firefight(")
        body = level[start:]
        for forbidden in ("save_write(", "save_vmu_write(", "settings_save("):
            self.assertNotIn(forbidden, body)   # the mode writes nothing
        self.assertIn("#define VERSION 45", read("src/settings.c"))   # HALOCFG is untouched

    def test_ring_only_what_the_host_has(self):
        level = read("src/level.c")
        self.assertIn("!ff_pak_has(table, mcount, d->model_tag) || !ff_pak_has(table, mcount, d->fp_model)", level)
        self.assertIn('{ "c40", NULL }, { "d40", NULL }, { "b30", NULL }', level)   # the hosts: Two Betrayals on disc 2 (d40 next), b30 for the Covenant on disc 1 (ff_hosts)
        self.assertIn("if (!h->folder) m = firefight_map_index(h->map, disc);", level)

    def test_waves_wiring(self):
        level = read("src/level.c")
        for needle in ("PROFILE_JOB(FP_SCRIPT, firefight_tick(dt,ff_accept,ff_back));", "if(firefight_mode) firefight_kill(id);", "firefight_hud();",
                       "if(firefight_mode && weapon.kind<WPN_TYPES) ff.shots[weapon.kind]++;", "campaign_synth_unit(&campaign, row,", "campaign_dynamic_enable(&campaign);",
                       "named_tag(\"edom\", list[i].model)", "named_tag(\"vtca\", list[i].variant)", "loading_bsp = 0;", "ff_dir_init(&ff.dir,",
                       "if(ff.leave) { paused=6;break; }", "firefight_drops_trim();", "firefight_rearm_ring();"):
            self.assertIn(needle, level, needle)
        self.assertIn("_Static_assert(MENU_FF_SIDES <= FF_SIDES", level)   # the menu's third side is QUARANTINE (MENU_FF_SIDES 3)
        self.assertIn("unsigned level_firefight_sides(void)", level)
        self.assertIn("menu.ff_sides = level_firefight_sides();", read("src/main.c"))
        main = read("src/main.c")   # F-FF-DISC-PROMPT: START on a side the other disc hosts asks for it before the run, B goes back to the page
        self.assertIn("} else if(action==9 && !ff_disc_ready(&menu)) {", main)
        self.assertLess(main.index("action==9 && !ff_disc_ready(&menu)"), main.index("} else if(action==9) {"))
        ready = main[main.index("static int ff_disc_ready(menu_t *m) {"):]
        ready = ready[:ready.index("\n}\n")]
        self.assertIn("disc_prompt_ensure((unsigned)map)", ready)
        self.assertIn("return ok && menu_ff_side_ok(m, m->ff_side);", ready)
        self.assertIn("firefight_map_index(ff_hosts[side][0].map, 0xFFFFu)", read("src/level.c"))   # the same map level_firefight_sides numbers the disc from
        self.assertIn("case PAGE_FIREFIGHT: page_firefight(&p, m); return 1;", read("src/menu_draw.c"))

    def test_waves_docs_agree_with_the_numbers(self):
        waves = read("src/firefight_waves.h")
        for needle in ("#define FF_PRE_WAVE_S 30.0f", "#define FF_LIVE_CAP 12", "#define FF_WAVE_MAX_S 150.0f", "#define FF_CLEAR_LIVE 0", "#define FF_BREAK_S 12.0f", "2u + 2u *",
                       "#define FF_STYLE_HEADSHOT 3u", "#define FF_STYLE_NO_DAMAGE 10u", "0.14f"):
            self.assertIn(needle, waves, needle)
        readme = read("docs/GAME_GUIDE.md")
        for needle in ("**30 seconds**", "**2 + 2w**", "**12 alive at once**", "**ends when all its enemies are dead**", "**12 seconds**", "**40 %**", "x 0.14", "= 176"):
            self.assertIn(needle, readme, needle)

    def test_record_wiring(self):
        level = read("src/level.c")
        for needle in ("firefight_record_run();", "ffr_insert(ff_record_to, &e)", "_Static_assert(FFR_WEAPONS == WPN_TYPES"):
            self.assertIn(needle, level, needle)
        main_c = read("src/main.c")
        self.assertIn("firefight_vmu_save(&menu.ff_table)", main_c)
        self.assertIn("firefight_vmu_load(&menu.ff_table)", main_c)
        self.assertIn("case PAGE_FF_SCORES: page_ff_scores(&p, m); return 1;", read("src/menu_draw.c"))
        self.assertIn('#define FFR_FILE_NAME "HALOFIRE"', read("src/firefight_record.h"))
        self.assertIn("#define VERSION 45", read("src/settings.c"))   # HALOCFG untouched
        self.assertNotIn("settings_save(", read("src/firefight_vmu.c"))
        self.assertIn("**best sixteen runs**", read("docs/GAME_GUIDE.md"))
        record = read("src/firefight_record.h")
        for needle in ("#define FFR_MAX 16", "#define FFR_ENTRY_BYTES 30", '#define FFR_MAGIC "FFR2"', "ffr_players_text"):
            self.assertIn(needle, record, needle)
        self.assertNotIn("firefight_set_match", read("src/level.h") + read("src/level.c"))   # PLAYERS (the HALOFIRE flag bits) is the one source of the match: no second setter
        self.assertIn("ff_match_bots = (int)ffa_bots_for(ffa_players_from_flags(record ? record->flags : 0u));", level)
        self.assertIn("ff.bots = (uint8_t)made;", level)   # the record carries the bots really stood up
        self.assertIn("e.humans = ff.humans; e.bots = ff.bots;", level)

    def test_third_person_wiring(self):
        level = read("src/level.c")
        for needle in ("#define FIREFIGHT_THIRD_PERSON 1", "static void firefight_player_body(void)", "firefight_player_body();   /* FIREFIGHT's third person Chief */",
                       "if (ff_tp_active()) {", "|| (firefight_mode && chase_view_on) || zoom_level >= 0)"):
            self.assertIn(needle, level, needle)
        self.assertIn("**Third person**", read("docs/GAME_GUIDE.md"))

    def test_tp2_host(self):
        inc = sh4zam_include()
        if inc is None:
            self.skipTest("needs third_party/SH4DER-PVR/third_party/sh4zam")
        self.assertIn("firefight_tp_test: ok", FirefightHost.run_c(self, ["tests/firefight_tp_test.c"], ["-I", str(inc)]))

    def test_tp2_wiring(self):
        """TP2 (FIREFIGHT third person): the Mass Effect style camera constants in one block, the spring, the aim through the reticle for shots, the melee and the grenade, the legs, the
        melee / throw clips, the throw released at the clip's key frame; first person and the campaign keep the eye ray."""
        level = read("src/level.c")
        tp = read("src/firefight_tp.h")   # the camera's constants are one block there (tests/firefight_tp_test.c pins the response times)
        block = tp[tp.index("#define FF_TP_BACK"):tp.index("#define FF_TP_BEND_COS") + 80]
        for name in ("FF_TP_RIGHT", "FF_TP_UP", "FF_TP_AIM_BACK", "FF_TP_SOCKET_BACK", "FF_TP_LAG", "FF_TP_LAG_MAX", "FF_TP_SWAP_BLOCK", "FF_TP_MIN_AHEAD", "FF_TP_BEND_COS"):
            self.assertIn("#define " + name + " ", block, name)
        self.assertNotIn("#define FF_TP_", level)
        self.assertNotIn("FF_TP_LOOKAHEAD", level + tp)   # the old lookahead cancelled the run's trail
        for needle in ("fftp_cam_follow(&ff_tp_cam, cam, offset, dt, pos);", "if (coll_trace(cam, pos, FF_TP_RADIUS, &t) && t.fraction < 1.0f) {",
                       # aim_line.h (tests/test_aim_line.py): the ray of this frame's camera, traced from abreast of the body through what his shots strike
                       "aim_line_segment(o, aim_fwd, unit, start, end);", "gameplay_player_aim_point(&gameplay, start, end, &combat_world, p);",
                       "fftp_converge(cam, aim_fwd, p, FF_TP_MIN_AHEAD, FF_TP_BEND_COS, out);",
                       "const int tp_aim = ff_tp_aim(fire_dir, tp_hit);", "if(!ff_tp_aim(dir,NULL)) memcpy(dir,aim_fwd,sizeof(dir));",
                       "ff_tp_action_start(FF_TP_ACT_MELEE);", "ff_tp_action_start(FF_TP_ACT_THROW);", "player_throw_step((co.held>>ACT_GRENADE)&1)==GTHROW_EV_RELEASE",
                       'anim_find(&m->graph->set, "stand rifle throw-grenade")', 'snprintf(act, sizeof(act), "%.4s melee", d->label);',
                       '"turn-left"', '"turn-right"', "fftp_pose_in_t pose_in = {", "int clip = fftp_pose(&pose_in, &one_shot), looping = !one_shot;",   # the pose is firefight_tp.h's (tests/test_firefight_tp_pose.py)
                       "units.c:10366-10371", "bipeds.c:4366", "ff_tp_reset();"):
            self.assertIn(needle, level, needle)
        # #470 (her 2026-11-23, the throw rate was far too fast): the campaign and FIREFIGHT run the online ENDING / WAIT_RELEASE throw clock too (units.c:5977-6000), in the MP image and the campaign image alike.
        throw_step = level[level.index("static int player_throw_step(int held) {"):]
        throw_step = throw_step[:throw_step.index("\n}") + 2]
        self.assertEqual(re.sub(r"\s+", "", throw_step),
                         "staticintplayer_throw_step(intheld){"
                         "returngthrow_step_online(&player_throw,gameplay.tick,held);}")
        self.assertIn("#define player_throw_step(held) gthrow_step_online(&player_throw,gameplay.tick,held)", level)
        body = level[level.index("static void firefight_player_body(void) {"):]
        self.assertIn("if (!ff_tp_active()", body[:300])   # no frame of waiting for chase_view_on
        tp = level[level.index("static int ff_tp_aim(float out[3], float hit[3]) {"):]
        self.assertIn("if (!ff_tp_active() || !chase_view_on) return 0;", tp[:200])   # first person: the eye ray, unchanged
        self.assertIn("float gameplay_ray_actors(const gameplay_t *g, const float origin[3], const float dir[3], float limit);", read("src/gameplay.h"))
        readme = read("docs/GAME_GUIDE.md")
        self.assertIn("over the right shoulder", readme)
        self.assertNotIn("1.5 wu behind and 0.3 wu above", readme)

    def test_arena_wiring(self):
        level = read("src/level.c")
        for needle in ("ff_world.arena = &ff_arenas[arena];", "int side, int arena, ffr_table_t *record", "ff_ring_spot(&ff_world, i, pos)", "(ff.side | ff.pick << 4)",
                       '_Static_assert(MENU_FF_ARENAS <= FF_PICKS'):
            self.assertIn(needle, level, needle)
        self.assertIn("{ \"TERMINUS\", 14.0f", read("src/firefight.h"))
        self.assertIn("menu.ff_side,menu.ff_arena,&menu.ff_table", read("src/main.c"))
        self.assertIn("**TERMINUS**", read("docs/GAME_GUIDE.md"))

    def test_gravity_wiring(self):
        for path, needle in (("src/bipmove.c", "p->new_velocity[2] = p->velocity[2] - BIPMOVE_G;"), ("src/actor_mover.c", "BIPMOVE_G - AMOVE_PLAYER_GRAVITY * bipmove_gravity_scale()"),
                             ("src/gameplay.c", "d->grav_per_tick2 * gravity_scale * t;"), ("src/fx.c", "p->grav * gravity_scale * dt"), ("src/vehicle.c", "-ph->mass * ph->gravity_scale * VEHICLE_G)"),
                             ("src/level.c", "fall_speed += AMOVE_PLAYER_GRAVITY * bipmove_gravity_scale() * dt;"), ("src/level.c", "firefight_gravity(bsp_arena ? 1.0f : ff_arenas[arena].gravity_scale);"),
                             ("src/level.c", "    firefight_gravity(1.0f);")):
            self.assertIn(needle, read(path), (path, needle))
        for path, needle in (("src/bipmove.c", "static float gravity_scale = 1.0f;"), ("src/gameplay.c", "static float gravity_scale = 1.0f;"), ("src/fx.c", "static float gravity_scale = 1.0f;"), ("src/vehicle.c", "static float gravity_scale = 1.0f;")):
            self.assertIn(needle, read(path), (path, needle))   # the default is the Halo constant everywhere
        self.assertIn("half gravity", read("docs/GAME_GUIDE.md").lower())

    def test_mayhem_wiring(self):
        level = read("src/level.c")
        for needle in ("static void firefight_mayhem_shape(int slot, gameplay_actor_t *a)", "gameplay_set_speed_scale(slot, 0.35f)", "p->scale=ff.row_scale[a->id];", "ff_arenas[arena].mayhem);", "firefight_callouts(FF_C_MAYHEM);",
                       "FF_GIANTS_MAX", "FF_CARRIERS_MAX"):
            self.assertIn(needle, level, needle)
        waves = read("src/firefight_waves.h")
        for needle in ("#define FF_MAYHEM_LIVE_CAP 16", "#define FF_MAYHEM_EXTRA_UNITS 12", "#define FF_MAYHEM_BURST 3u", "#define FF_MAYHEM_INTERVAL_K 0.5f"):
            self.assertIn(needle, waves, needle)
        self.assertIn("actor_speed_scale[slot] = actor_clip_speed[slot] = 0.0f;", read("src/gameplay.c"))   # a fresh spawn walks at its kind's speed (F-AI-SPEED step 2: no clip speed yet)
        self.assertIn("**MAYHEM**", read("docs/GAME_GUIDE.md"))

    def test_music_wiring(self):
        level = read("src/level.c")
        for needle in ("static void firefight_music(int side, int arena, int wave)", "discog_fight_tag(side, ff_arena_music(arena) == FF_ARENA_TERMINUS, wave < 1 ? 1 : wave)",
                       "firefight_music(ff.side, ff.arena, ff.dir.wave);", "firefight_music(side, arena, 1);", "if (want == ff_music_want) return;",
                       "dialogue_init(\"/cd/\" FF_MUSIC_DIR) == 0 || (ff_music_map_index = 1, dialogue_init(NULL) == 0)", "#define FF_MUSIC_DIR \"ffmusic\"",
                       "dialogue_music_stop();", "#include \"discography.h\""):
            self.assertIn(needle, level, needle)   # her ruling 2026-10-27: the side's song, never restarted by a wave; TERMINUS No God Amongst Men from wave 8
        self.assertIn("discog_fight_tag", read("src/discography.h"))
        self.assertNotIn("discog_arena_track", level)
        # the review 2026-10-27: no silence unless no music file exists at all
        fn = level[level.index("static void firefight_music(int side, int arena, int wave) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("else if (want == DISCOG_TAG_NO_GOD && side_song && dialogue_music_start(side_song, campaign_music_volume) == DIALOGUE_OK) play = side_song;", fn)
        self.assertLess(fn.index("if (dialogue_init(NULL) == 0) ff_music_map_index = 1;"), fn.index("const uint32_t host = firefight_music_tag();"))   # the map's index before its loop
        self.assertLess(fn.index("dialogue_get_volumes(&voice, &music);"), fn.index("dialogue_set_volumes(voice, music);"))   # her SOUND levels survive the re-open

    def test_ammo_wiring(self):
        level = read("src/level.c")
        for needle in ("static unsigned firefight_pickup_amount(unsigned kind, unsigned amount)", "amount=firefight_pickup_amount(kind,amount);", "tags[FF_RING_INNER + s] = it->model_tag;",
                       "reserve=(unsigned)d->rounds_total_maximum/2u;", "weapon_give(&weapon, WPN_RIFLE, (unsigned)weapon_def(WPN_RIFLE)->rounds_total_maximum);"):
            self.assertIn(needle, level, needle)
        self.assertIn("#define FF_RING_ITEMS (FF_RING_INNER + FF_RING_OUTER)", read("src/firefight.h"))
        self.assertIn("**ammo boxes**", read("docs/GAME_GUIDE.md"))

    def test_floor_texture_wiring(self):
        level = read("src/level.c")
        for needle in ("static int ff_floor_entry = -1;", "pvr_poly_compile(&ff_floor_header, &c);", "prim_world(floor_tex ? &ff_floor_header : &ff_flat_header);", "if (floor_tex) prim_world(&ff_flat_header);",
                       "#define FF_FLOOR_TILE 3.0f", "gpu_texture *t = texture_for(ff_floor_entry);", 'levels\\\\d40\\\\bitmaps\\\\lt steel', 'levels\\\\b30\\\\bitmaps\\\\metal plate floor'):
            self.assertIn(needle, level, needle)
        self.assertIn("steel plate taken from the map", read("docs/GAME_GUIDE.md"))

    def test_prop_models_wiring(self):
        level = read("src/level.c")
        for needle in ("static void firefight_load_prop_models(", "if(firefight_mode) firefight_load_prop_models(pakf,table,mcount,loaded_as);", "static void firefight_prop_models_frame(void)", "firefight_prop_models_frame();",
                       "static void firefight_props_collide(void)", "firefight_props_collide();   /* every prop an objcoll instance", "objcoll_load(map_file(\"campaign/objcoll.pak\"));",
                       "radius < FF_PROP_RAY_R && (ff_world.live_count || ff_world.bsp) && objcoll_trace(a, b, radius, &o)", "scenery\\\\h_barricade_small\\\\h_barricade_small", "scenery\\\\c_storage\\\\c_storage",
                       "h oxy tank", "h computer bank", "box_only", "ff_prop_entry[p->kind] < 0 || !objcoll_loaded()", "uint8_t wreck;", "c_uplink", "tree_leafy_fallentrunk_short", "boulder_doublewide", "has no collision tag"):
            self.assertIn(needle, level, needle)
        self.assertNotIn("p->mesh", level)   # no primitive fallback: every live prop is a model
        table = level[level.index("static const struct { const char *host; unsigned n; ff_kind_row_t"):level.index("const char *host_id = map_info(map_current())->id;")]
        self.assertNotIn("vehicles", table)
        self.assertIn("d->cover = (uint8_t)ff_kind_is_cover(", level)
        self.assertIn("static void firefight_unstick(void)", level)
        self.assertIn("    firefight_unstick();\n", level)
        self.assertIn("static inline int ff_unstick(", read("src/firefight.h"))   # her 2nd playtest, item 9: no wreck or other vehicle is a prop
        header = read("src/firefight.h")
        for needle in ("#define FF_KINDS_MAX 16", "#define FF_PROPS_ALL 128", "#define FF_PROP_TRIS 4500u", "#define FF_HEAVY_MAX 2", "ff_props_place(", "ff_box_sweep(", "#define FF_PROP_RAY_R 0.1f"):
            self.assertIn(needle, header, needle)
        self.assertNotIn("FF_PROP_MODELS_MAX", header)
        self.assertNotIn("FF_PROPS_MAX", header)   # b2: no live set (every placed prop is drawn and solid)
        build = read("tools/assets/build_map.py")
        self.assertIn('"campaign/objcoll.pak", "campaign/objfeat.pak"', build)   # the props' collision tags ride on disc 1's ffmaw too

    def test_record_host(self):
        self.assertIn("firefight_record_test: ok", FirefightHost.run_c(self, ["tests/firefight_record_test.c"]))

    def test_waves_host(self):
        self.assertIn("firefight_waves_test: ok", FirefightHost.run_c(self, ["tests/firefight_waves_test.c"]))

    def test_spread_and_hunt_wiring(self):
        """Her second playtest: item 10 (spawns spread, also on a BSP arena's baked spots) and item 3 (the wave's last few close in)."""
        level, waves = read("src/level.c"), read("src/firefight_waves.h")
        self.assertIn("ff_spawn_point_spread(d->seed, d->wave, d->made, d->spawn_r, player, (const float (*)[2])d->recent, d->recent_n, p);", waves)
        self.assertIn("ff_dir_note_spawn(d, p[0], p[1]);", waves)
        self.assertIn("#define FF_HUNT_LIVE 3u", waves)
        for needle in ("firefight_hunt_tick(dt, live);", "if (!ff_dir_aggro(&ff.dir, live)) { ff.hunt_left = 0.0f; return; }", "if (!gameplay_actor_sees_target(a)) firefight_aggro(a);",
                       "if (a->last_seen < 1.0f) a->last_seen = 1.0f;", "ffsp_pick((const float (*)[3])spot, n, w, nw, (const float (*)[2])veh, nv, &ff.spawn_recent,"):
            self.assertIn(needle, level, needle)
        body = level[level.index("firefight_drops_trim();\n    firefight_hunt_tick"):]
        self.assertLess(body.index("firefight_hunt_tick(dt, live);"), body.index("firefight_routes_tick(dt);"))

    def test_overlay_host(self):
        self.assertIn("firefight_overlay_test: ok", FirefightHost.run_c(self, ["tests/firefight_overlay_test.c"]))

    def test_overlay_does_not_pause(self):
        """START in FIREFIGHT opens the overlay over the running game (OpenCE's multiplayer pause: player_control.c:611-626 / 655-659), never resident_pause; the player's input is
        zeroed; the frame goes on; nothing is saved, silenced, drained or freed."""
        level = read("src/level.c")
        loop = level[level.index("int level_view(const char *name"):]
        start = loop.index("firefight_overlay_start();")
        branch = loop[loop.rindex("if (firefight_mode && pause_menu && pause_draw) {", 0, start):start]
        self.assertIn("if (ff_start_tap && walk_mode && code_progress != 10)", branch)   # START's tap (a hold may be the chat wheel: firefight_chat_input)
        self.assertLess(start, loop.index("int action=resident_pause();"))   # the campaign keeps resident_pause, behind the FIREFIGHT branch
        self.assertIn("if(firefight_mode && (ff.report_on || !ffo_player_input(&ff_overlay) || ff_chat_owns)) memset(&co,0,sizeof(co));", loop)   # the overlay or the chat's typing / wheel
        self.assertLess(loop.index("memset(&co,0,sizeof(co));"), loop.index("controls_eval(") + 4000)
        frame = loop[loop.index("if(firefight_mode && ff_overlay.open) {"):loop.index("after_input:")]
        self.assertNotIn("continue;", frame[:frame.index("if(ff_overlay_was_open && !ff_overlay.open)") + 200])   # the frame goes on to the simulation
        self.assertIn("const int ff_pad=ffo_player_input(&ff_overlay) && !ff_chat_latch;", loop)   # the victory screen's A / B are not the menu's
        body = level[level.index("static ffo_t ff_overlay;"):level.index("static void firefight_hud(void) {")]
        for forbidden in ("settings_save(", "render_drain(", "pvr_mem_free(", "pvr_wait_ready(", "pause_active=", "pause_active =", "ambient_set_paused(", "hud_game_silence(", "resident_pause("):
            self.assertNotIn(forbidden, body, forbidden)
        self.assertIn("player_control_port_menu_has_controller", level)   # the OpenCE citation
        for needle in ("if (ff.report_on) return;", "pause_menu->page = PAGE_MAIN;", "video_apply_options(&pause_menu->video);",
                       "menu_save_failed(pause_menu, \"No save in FIREFIGHT. The new resolution applies from the main menu.\"", "static const ffa_t *ff_overlay_allies(void)", "static const ffc_t *ff_overlay_chat(void)", "static int ff_overlay_report(ffrep_t *out)"):
            self.assertIn(needle, body, needle)
        self.assertIn("firefight_overlay_draw();", level)
        self.assertIn("memset(&ff_overlay, 0, sizeof(ff_overlay));", level)
        readme, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        self.assertIn("- **PAUSE**: START does **not** stop the game", readme)
        self.assertIn("START does NOT pause OUTPOST FIREFIGHT", controls)
        self.assertNotIn("Pause (START) works as in the campaign", readme)
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("## OUTPOST FIREFIGHT START overlay", read("docs/archive/ui/MENU_LAYOUT.md"))

    def test_bot_poses(self):
        """The Chief-body bots: the stance clips of the weapon they carry, the directional walk, the crouch of a revive, and a downed or dead bot lying where it fell (a hard kill clip held at its last frame)."""
        level = read("src/level.c")
        body = level[level.index("static void firefight_bot_bodies(void) {"):level.index("static void sync_actor_models(void) {")]
        for needle in ("const unsigned k = a->weapon < WPN_TYPES ? a->weapon : WPN_TYPES;", "m->stance_idle[k] >= 0 ? m->stance_idle[k] : m->idle", "fftp_move_slot(f * 30.0f, r * 30.0f)",
                       "m->stance_dir[k][walk_slot[i]]", "(a->dcrouch & GP_DCROUCH_DOWN) || b->crouched", "m->stance_crouch[k]",
                       "anim_damage_head(&m->graph->damage, ANIM_DAMAGE_HARD_KILL, ANIM_DAMAGE_FRONT, ANIM_PART_GUT)", "m->graph->damage.landing_dead",
                       "const int down = b->state == FFA_DOWNED || b->state == FFA_DEAD;", "t = frames > 0 ? (float)(el < (uint32_t)frames ? el : (uint32_t)frames - 1u) : 0.0f;",
                       "p->bot = (uint8_t)(i + 1);"):
            self.assertIn(needle, body, needle)
        self.assertIn("pos = b->pos;", body)   # where it fell

    def test_object_reach_24(self):
        """FIREFIGHT draws enemies, bots, props, vehicles and allies to at least 40 wu (further than an arena is wide, fading in over the last 15%) at every quality, with the world's draw distance fixed at 30%; the saved settings untouched (tests/test_ff_fade.py)."""
        level = read("src/level.c")
        self.assertIn("#define FF_OBJECT_REACH 40.0f", level)
        apply = level[level.index("static void video_apply_options(const video_t *video) {"):]
        block = apply[apply.index("if (firefight_mode) {   /* FIREFIGHT: nothing in the arena is hidden by distance"):][:900]
        for needle in ("if (model_far < FF_OBJECT_REACH) model_far = FF_OBJECT_REACH;", "if (object_far > 0.0f && object_far < FF_OBJECT_REACH) object_far = FF_OBJECT_REACH;",
                       "far_gameplay = FF_OBJECT_REACH * (1.0f + REACH_FADE);"):
            self.assertIn(needle, block, needle)
        self.assertLess(apply.index("object_far = video_object_distance["), apply.index("if (firefight_mode) {   /* FIREFIGHT: nothing in the arena is hidden by distance"))   # after the slider
        self.assertIn("placement_enemy(pl) || pl->bot ||", level)   # a bot keeps its animation past MODEL_ANIM_FAR
        self.assertIn("at least **122 m**", read("docs/GAME_GUIDE.md"))   # 40 wu in the engine (FF_OBJECT_REACH), metres in the README

    def test_wave_mix_host(self):
        inc = sh4zam_include()
        if inc is None:
            self.skipTest("needs third_party/SH4DER-PVR/third_party/sh4zam")
        self.assertIn("firefight_mix_test: ok", FirefightHost.run_c(self, ["tests/firefight_mix_test.c"], ["-I", str(inc)]))

    def test_quarantine_sentinels(self):
        """Section 11: QUARANTINE (Covenant + Flood + a few flying sentinels; the sentinel roster, its wave kinds, the OpenCE flying biped's flight) and its wiring: FIREFIGHT only, the campaign's sentinel still hovers."""
        if sh4zam_include() is None:
            self.skipTest("needs third_party/SH4DER-PVR/third_party/sh4zam")
        self.assertIn("firefight_sentinel_test: ok", FirefightHost.run_c(self, ["tests/firefight_sentinel_test.c"]))
        level = read("src/level.c")
        self.assertIn('#include "outpost.h"', level)
        self.assertIn('[FF_SIDE_QUARANTINE] = { { "c40", NULL }, { "d40", NULL }, { "c40", FF_C40_FOLDER }, { "d40", FF_MAW_FOLDER } },', level)
        self.assertIn("if (side == FF_SIDE_QUARANTINE && !OUTPOST_RELEASE) continue;", level)
        self.assertIn("if ((ff_ros.groups >> FF_GROUP_SENTINEL & 1u) && firefight_sentinels_alive()) firefight_sentinels_tick(dt);", level)   # the flight runs whenever a sentinel is alive, not by side
        self.assertNotIn("FORERUNNER", read("src/firefight_waves.h"))
        self.assertNotIn("QUARANTINE stand-in", level)                                   # contracts 20-27 are real QUARANTINE waves
        self.assertIn("ffm_compose_mixed(&ff_mix, ff_mix_e, ff_mix_n, wave, tier, count, ff.dir.seed, budget, pct);", level)
        self.assertIn("ff_wave_kill_weighted(&ff.wave, ff.dir.clock, flags, dead && dead->kind == GP_SENTINEL_K ? FF_SENTINEL_SCORE_K : 1u, &callouts);", level)
        self.assertIn("const int special_full = firefight_specials_alive() >= ff_special_cap_run;", level)
        self.assertIn("static const unsigned char FF_SPECIAL_CAP_BY_DIFFICULTY[FF_DIFFS] = { 1, 1, 2, 3 };", read("src/firefight_mix.h"))
        self.assertIn("if(firefight_mode && a->kind==GP_SENTINEL_K) return 0;", level)   # no gravity on a flying sentinel
        self.assertIn("if (ff_ros.kind[ri] == GP_SENTINEL_K) { ffs_init(&ff.fly[row], ff.dir.seed, row); at[2] += ff.fly[row].alt; }", level)
        self.assertIn("static int hovers(unsigned kind) { return kind == GP_SENTINEL_K || kind == GP_MONITOR; }", read("src/gameplay.c"))   # the campaign is unchanged
        self.assertIn("**QUARANTINE** (Covenant, Flood and a few sentinels together", read("docs/GAME_GUIDE.md"))

    def test_outpost_missions(self):
        """O6: the 8 mission arenas (6 new flat rows), the open graph, the picks and the briefings; the wave 10 victory clears the contract, the run's end writes HALOPOST once."""
        if sh4zam_include() is None:
            self.skipTest("needs third_party/SH4DER-PVR/third_party/sh4zam")
        self.assertIn("outpost_missions_test: ok", FirefightHost.run_c(self, ["tests/outpost_missions_test.c"]))
        level = read("src/level.c")
        victory = level[level.index("    if (events & FF_EV_VICTORY) {"):][:400]
        self.assertIn("firefight_mission_clear();", victory)
        record = level[level.index("static void firefight_record_run(void) {"):][:5000]   # the run record grew (armour earned, the mission record): window widened
        self.assertIn("firefight_mission_record();", record)
        for needle in ("ff.mission = -1;",
                       "custom FIREFIGHT has no contract identity",
                       "ff.mission_first = (uint8_t)ops_contract_clear(&outpost, (unsigned)ff.mission, (unsigned)ff.side);",
                       "if (picks >> opm_arenas[OPM_LANDFALL].bsp_pick & 1u) picks &= ~(1u << ff_row_pick(FF_ARENA_LANDFALL));",
                       "if (OUTPOST_RELEASE) for (int row = FF_ARENA_LANDFALL; row < FF_ARENAS; row++) picks |= 1u << ff_row_pick(row);",
                       "const int run_pick = bsp_arena ? pick : ff_row_pick(arena);",
                       "firefight_music(ff.side, ff.arena, ff.dir.wave);"):
            self.assertIn(needle, level, needle)
        self.assertNotIn("outpost_store()", victory)   # no VMU write in the middle of the fight
        self.assertIn("SALT PAN", read("docs/GAME_GUIDE.md"))

    def test_wave_mix_wiring(self):
        """The composer picks every unit (kind and weapon by the wave); the weapon override is applied every tick; the shot's sound follows the actor's own trigger."""
        level = read("src/level.c")
        spawn = level[level.index("static int firefight_spawn(const ff_order_t *o) {"):]
        for needle in ("const int tier = ff_kind_wave_at(wave, ff.dir.step);",
                       "const unsigned count = ff_wave_units_at(wave, ff.dir.step) + (ff_dir_is_mayhem(&ff.dir) ? FF_MAYHEM_EXTRA_UNITS : 0u), budget = ff_budget_at(ffm_budget(wave), ff.dir.step);",
                       "} else ffm_compose_at(&ff_mix, ff_mix_e, ff_mix_n, wave, tier, count, ff.dir.seed, budget);",
                       "const ffm_unit_t *mu = special_full ? ffm_next_avoiding(&ff_mix, ff_mix_e, &avoided) : ffm_next(&ff_mix);", "ff_row_weapon[row] = row_weapon;"):
            self.assertIn(needle, spawn[:6000], needle)
        for needle in ("a->ai_trigger = ff_kind_trigger[k];", "ff_mix_apply_weapons();", "ff_mix_reset();", "m->stance_idle[k] >= 0) e->override_mask |=",
                       "const wpn_trigger_def_t *t=weapon_trigger_at(ga->ai_trigger);"):
            self.assertIn(needle, level, needle)
        self.assertIn("waves 1-2 are grunts", read("docs/GAME_GUIDE.md"))
        ghost = level[level.index("static void firefight_ghost_wave_start(void) {"):]
        self.assertIn("ff_spawn_forced = 1;", ghost[:2500])   # the Ghost's driver keeps its roster entry: the composer does not pick it
        self.assertIn("if (!ff_spawn_forced) {   /* the composer", spawn[:3000])

    def test_arena_bsp_hole_held_before_the_run_state(self):
        """#115 (her log: a d40 run, quit, FIREFIGHT a10b: needs 3,668,920 B, largest 3424 KB): the arena BSP's hole is held after the run state goes and before map.bin, the rows and
        the start state carve it, as a campaign start holds it; load_assets takes or frees it; the run's exit gives it back."""
        level = read("src/level.c")
        body = level[level.index("int level_firefight("):]
        hold = body.index("if (bsp_arena) campaign_bsp_hold_size(campaign_bsp_file_size(bsp_arena->bsp));")
        self.assertLess(body.index("ai_state_release(&checkpoint.ai); spawn_tables_reserve(0);"), hold)
        self.assertLess(hold, body.index("map_data_load() < 0"))
        self.assertLess(hold, body.index("campaign_begin_state(1) < 0"))
        self.assertLess(hold, body.index("const int status = level_view(bsp_arena ? bsp_arena->bsp"))
        leave = body.index("campaign_bsp_placeholder_free();   /* #115")
        self.assertLess(body.index("level_firefight_contract_free();"), leave)
        self.assertLess(leave, body.index("level_set_map(entry_map);"))

    def test_points_text(self):
        """#118 (Gouache final 2026-11-08): POINTS is the score, SUPPLY what is spent; the wave banner drops RESUPPLY (it named the ring put out again); a non-OUTPOST crate says AMMO +1 MAG."""
        level = read("src/level.c")
        self.assertIn('by_timer ? "WAVE %d OVER  +%d POINTS" : "WAVE %d CLEARED  +%d POINTS", wave, gained);', level)
        self.assertIn('snprintf(t, sizeof(t), "AMMO +1 MAG");', level)
        self.assertNotIn('"RESUPPLY"', level)
        self.assertIn('ffo_row(s, lx, w, 188, "POINTS", line);', level)
        self.assertIn('"WAVE %d    POINTS %d    KILLS %u", d->wave, ff.score, ff.kills);', level)
        self.assertIn('"POINTS %d    KILLS %u", ff.score, ff.kills);', level)
        guide = read("docs/GAME_GUIDE.md")
        self.assertIn("POINTS are your score. SUPPLY is what you spend at the terminal and the base.", guide)
        self.assertNotIn("(RESUPPLY)", guide)

    def test_maw_on_disc_1(self):
        """Disc 1 hosts the Flood on the Maw's FIREFIGHT-only copy (ffmaw, build_map.stage_firefight_host); COVENANT stays b30 there; one table, side -> hosts in order."""
        level = read("src/level.c")
        for needle in ('[FF_SIDE_FLOOD]    = { { "c40", NULL }, { "d40", NULL }, { "c40", FF_C40_FOLDER }, { "d40", FF_MAW_FOLDER } },', '[FF_SIDE_COVENANT] = { { "c40", NULL }, { "d40", NULL }, { "b30", NULL }, { "d40", FF_MAW_FOLDER } },',
                       'snprintf(path, sizeof(path), "/cd/%s/models.pak", folder);', "level_set_map_folder((unsigned)host, host_folder);",
                       "static void level_set_map_folder(unsigned map, const char *folder) {", "if (!map_select_folder(map, folder)) return;"):
            self.assertIn(needle, level, needle)
        body = level[level.index("int level_firefight("):]
        self.assertLess(body.index("level_set_map_folder((unsigned)host, host_folder);"), body.index("level_set_map(entry_map);"))   # the menu's map and folder come back
        self.assertNotIn("disc 2 only", read("src/menu_draw.c"))
        self.assertIn("Infection, combat and carrier forms. Their guns drop for you.", read("src/menu_draw.c"))   # G4: the note no longer names discs (the FIGHT card names a disc only when it must)
        self.assertIn("int map_select_folder(unsigned map, const char *folder);", read("src/map.h"))
        readme = read("docs/GAME_GUIDE.md")
        self.assertIn("**FLOOD** (both discs", readme)

    def test_frame_rate_host(self):
        self.assertIn("firefight_fps_test: ok", FirefightHost.run_c(self, ["tests/firefight_fps_test.c", "src/settings.c", "src/menu.c", "src/lang.c", "src/controls.c", "src/map.c"]))

    def test_frame_rate_writes_no_settings(self):
        """FRAME RATE 60 runs on an in-memory video set: the pause resume never saves it, level_firefight puts the saved set back and keeps the dirty flag
        unless something outside the video set changed (firefight_fps_test.c checks that the restored set packs to the same HALOCFG bytes)."""
        level = read("src/level.c")
        for needle in ("if(pause_menu->dirty && !ff_profile_held) {", "ff_fps60 = !(record && (record->flags & FFR_FLAG_FPS30));",
                       "video_firefight_profile(video, 1, &ff_video);", "settings_pack(pause_menu, ff_cfg_before);", "pause_menu->video = ff_video;",
                       "const int status = level_view(bsp_arena ? bsp_arena->bsp : \"ff\", controls, run_video, 1);", "pause_menu->video = ff_video_saved;",
                       "pause_menu->dirty = memcmp(ff_cfg_before, ff_cfg_after, SETTINGS_SIZE) ? 1 : ff_dirty_before;", "ff_profile_held = 0;"):
            self.assertIn(needle, level, needle)
        body = level[level.index("int level_firefight("):]
        self.assertLess(body.index("pause_menu->video = ff_video_saved;"), body.index("return result;"))   # restored before every return after the hand-over
        self.assertEqual(body[:body.index("return result;")].count("return "), 2)   # the two early returns come before the hand-over
        self.assertLess(body.index("return -1; }"), body.index("ff_profile_held = 1;"))
        self.assertIn("menu.ff_table.flags!=ff_flags_card", read("src/main.c"))   # the choice is written with the table, to HALOFIRE
        menu_c = read("src/menu.c")
        self.assertIn("video_apply_preset(out, VIDEO_PRESET_PERFORMANCE);", menu_c)
        self.assertIn("m->ff_table.flags ^= FFR_FLAG_FPS30;", menu_c)

    def test_frame_rate_debug_row_and_docs(self):
        self.assertIn('"FF %s  %.0f fps  %.1f ms  busy %.1f  worst %lu  alive %u/%u  tris %lu"', read("src/level.c"))
        draw = read("src/menu_draw.c")
        self.assertIn('"FRAME RATE", rate_value', draw)
        readme, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        for text in (readme, controls):
            self.assertIn("FRAME RATE", text)
            self.assertIn("PERFORMANCE", text)
        self.assertIn("FIGHT, ARENA, DIFFICULTY, FRAME RATE, PLAYERS, START and HIGH SCORES", controls)
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("FIGHT, ARENA, DIFFICULTY, FRAME RATE, PLAYERS, START, HIGH SCORES", read("docs/archive/ui/MENU_LAYOUT.md"))
        for word in ("RAM", "VRAM", "memory", "CPU", "GPU"):   # the lead's rule for menu notes: what the option does, not what it costs
            self.assertNotIn(word, draw[draw.index("static const char *const rate_notes"):draw.index("const int rate =")])

    def test_difficulty_row_and_docs(self):
        """DIFFICULTY (docs/archive/outpost/OUTPOST_MISSIONS.md 3.1, M1): the row after ARENA, the HALOFIRE flag bits, the step into the run, the score once, the words on the HIGH SCORES list, the docs.
        The numbers are host tested by tests/firefight_waves_test.c (step 3 = today), firefight_record_test.c (the bits) and menu_test.c (the row)."""
        menu_h, menu_c, draw, level = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/level.c")
        self.assertIn("#define MENU_FF_ROW_DIFF 2", menu_h)
        self.assertIn("m->ff_table.flags = (uint8_t)ffd_flags_with_level(m->ff_table.flags, next);", menu_c)
        self.assertIn('list_row(p, MENU_FF_ROW_DIFF, "DIFFICULTY", diff_value', draw)
        self.assertLess(draw.index('list_row(p, 1, "ARENA"'), draw.index('"DIFFICULTY", diff_value'))
        self.assertLess(draw.index('"DIFFICULTY", diff_value'), draw.index('"FRAME RATE", rate_value'))
        self.assertIn("ff_match_level = ffd_level_from_flags(record ? record->flags : 0u);", level)
        self.assertIn("ff_dir_set_step(&ff.dir, cc ? ff_step_of(cc->stars, contract_diff) : ff.mission >= 0 ? (unsigned)FF_STEP_TODAY : ff_match_step);", level)   # M3: a chain contract plays ff_step_of(stars, level); an old mission step 3
        self.assertIn("if (!ff.row_diff[row] && ff.dir.step != FF_STEP_TODAY) { ff.row_diff[row] = 1; ff.diff_owed++; }", level)   # the health is owed until the unit is resident
        self.assertIn("firefight_difficulty_owed();", level[level.index("static void firefight_tick("):])
        self.assertIn("ff_step_score(ff_wave_close(&ff.wave, wave, health, &callouts), ff.dir.step)", level)
        self.assertEqual(level.count("ff_step_score("), 2)   # once per wave: the closed wave and the open one, never on the total
        self.assertIn("ffr_entry_set_difficulty(&e, ff.dir.step, ff.contract ? (unsigned)ff.contract_level : ff.mission >= 0 ? (unsigned)FF_DIFF_NORMAL : ff_match_level, ff.contract);", level)
        self.assertIn("ff_wave_units_at(wave, ff.dir.step)", level)   # the composer's count is the director's
        self.assertIn("DEPARTURE, not OpenCE", read("src/firefight_difficulty.h"))
        note = draw[draw.index("} else if (m->ff_row == MENU_FF_ROW_DIFF) {"):draw.index("} else if (m->ff_row == MENU_FF_ROW_FPS) {")]
        for word in ("RAM", "VRAM", "memory", "CPU", "GPU", " wu", "triangle", "vert"):
            self.assertNotIn(word, note)
        readme, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        self.assertIn("- **DIFFICULTY**", readme)
        for words in ("**EASY**", "**HEROIC**", "**LEGENDARY**", "points x 0.80", "points x 1.15", "points x 1.30", "**14 alive**"):
            self.assertIn(words, readme)
        self.assertIn("on DIFFICULTY EASY, NORMAL, HEROIC or LEGENDARY", controls)
        if (ROOT / "docs/archive/outpost/OUTPOST_MISSIONS.md").exists():
            self.assertIn("bits 4-6", read("docs/archive/outpost/OUTPOST_MISSIONS.md"))


class OutpostRouteReviewPins(unittest.TestCase):
    """The lead's review of the OUTPOST route / wave patches (2026-10-27): the eight fixes stay in."""

    def test_route_and_wave_fixes(self):
        level, waves = read("src/level.c"), read("src/firefight_waves.h")
        # (1) a melee form is steered only beyond 1.5 wu; (4) hysteresis 4.0 / 5.0 for the armed
        self.assertIn("const float keep = gameplay_actor_melee_only(a) ? FF_CHASE_MELEE : r->owns ? FF_CHASE_FORGET : FF_CHASE_START;", level)
        self.assertIn("#define FF_CHASE_MELEE 1.5f", level)
        # (3) at most FF_ROUTE_SEARCHES route searches a tick, round robin
        self.assertIn("if (ai_nav_path_calls - calls0 >= FF_ROUTE_SEARCHES) { if (over < 0) over = i; continue; }", level)
        self.assertIn("ff_route_first = over >= 0 ? (unsigned)over : (first + 1u) % GP_MAX_ACTORS;", level)
        # (5) no steering while crouch_halts
        self.assertIn("if (gameplay_actor_crouch_halts(&gameplay, a)) continue;", level)
        self.assertNotIn("under its per-frame budget", level)
        # (2) one probe a body
        sep = level[level.index("static void firefight_separate(void) {"):]
        sep = sep[:sep.index("\n}\n")]
        self.assertEqual(sep.count("bip_probe("), 1)
        # #94: campaign play keeps its bodies apart too (never a scene); infection forms (passes_through_bipeds), the monitor and a custom_animation unit keep their spot there, FIREFIGHT unchanged
        self.assertIn("} else if(campaign_mode && !mp_mode && !cinema_mode) PROFILE_JOB(FP_AI, firefight_separate());", level)
        self.assertIn("return !firefight_mode && (a->kind == GP_INFECTION || a->kind == GP_MONITOR || (actor_custom[i].on && actor_custom[i].id == a->id));", level)
        self.assertEqual(sep.count("separate_skips("), 2)
        # (6) the last wave's LOST unit: moved, else killed by the normal death event
        lost = level[level.index("static void firefight_lost_tick(void) {"):]
        lost = lost[:lost.index("\n}\n")]
        self.assertIn("firefight_spawn_spot(&o, where);", lost)
        self.assertIn("gameplay_damage_actor(&gameplay, i, 1.0e6f, &combat_world);", lost)
        self.assertIn("#define FF_LOST_MOVE_S 45.0f", level)
        self.assertIn("firefight_lost_tick();", level)
        self.assertIn("level.c firefight_lost_tick", waves)
        # (7) refunds only for 'no free row', capped; a permanent failure drops the order
        self.assertIn("if (!pkg || !ff_ros.count) return -2;", level)
        self.assertIn("if (no_row && ++refund_tries <= FF_REFUND_TRIES) { ff_dir_refund(&ff.dir, no_row);", level)
        # (8) a boarding bot is never left inside the hull
        self.assertIn("firefight_board_release(b, wi);", level)


if __name__ == "__main__":
    unittest.main()
