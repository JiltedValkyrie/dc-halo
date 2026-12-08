"""GitHub #33 skull pickups and effects, source pins (the behaviour is in tests/gameplay_test.c skull_effects, weapon_test.c bandanna, profile_pages_test.c):
the places in src/skull_places.h equal tools/assets/skull_places.json, only a shipped skull with a clear found bit spawns, the pickup floats, taking it is a find (one write), and every effect sits behind
the one campaign-only gate."""
import json
import re
import shutil
import sys
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings  # noqa: E402  (D2: source() is the English view of a hooked file)


def read(name):
    text = lang_strings.source(ROOT / name) if name in ("src/level.c", "src/hud_game.c") else (ROOT / name).read_text(encoding="utf-8", errors="replace")
    return text.replace("\r\n", "\n")


class SkullPlaces(unittest.TestCase):
    def test_header_equals_the_tools_json(self):
        data = json.loads(read("tools/assets/skull_places.json"))
        header = read("src/skull_places.h")
        rows = re.findall(r'\{ "(\w+)", (\d), (\d), \{ 0, 0 \}, \{ ([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f \} \}', header)
        self.assertEqual(len(rows), len(data["places"]))
        self.assertIn("#define SKULL_PLACE_COUNT %d" % len(rows), header)
        for (name, skull, bsp, x, y, z), place in zip(rows, data["places"]):
            self.assertEqual(name, place["map"])
            self.assertEqual(data["skulls"][int(skull)], place["skull"])
            self.assertEqual(int(bsp), place["bsp"])
            self.assertEqual([float(x), float(y), float(z)], [place["x"], place["y"], place["z"]])

    def test_header_is_what_the_generator_writes(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import gen_skull_places as G
        self.assertEqual(G.expected(), read("src/skull_places.h"))
        self.assertEqual(G.main(["--check"]), 0)

    def test_shipped_skulls_have_a_place(self):
        shipped = int(re.search(r"#define PRF_SKULL_SHIPPED (0x[0-9a-fA-F]+)u", read("src/profile.h")).group(1), 16)
        header = read("src/skull_places.h")
        placed = {int(s) for s in re.findall(r'\{ "\w+", (\d), \d, \{ 0, 0 \}', header)}
        for skull in range(7):
            if shipped >> skull & 1:
                self.assertIn(skull, placed, "a shipped skull needs a place to be found")

    def test_pickup_wiring(self):
        level, gameplay = read("src/level.c"), read("src/gameplay.c")
        self.assertIn("GP_PICKUP_SKULL = GP_PICKUP_CAMO + 1", read("src/gameplay.h"))
        self.assertIn("GP_PICKUP_KINDS = GP_PICKUP_SKULL + 1", read("src/gameplay.h"))
        self.assertIn("if (!(PRF_SKULL_SHIPPED >> p->skull & 1u)) continue;", level)   # shipped; a found skull stays at its place until held or dropped
        self.assertIn("if (!skull_world_ok() || profile.debug_cheating || cinematic_on) return;", level)
        self.assertIn("    skull_pickups_populate(feet);", level)
        self.assertIn("(p->kind == GP_PICKUP_SKULL && (p->id >> 24) == 0x53u)) continue;", level)   # a skull at its place floats, a dropped one falls
        self.assertIn("const int found = prf_find(&profile, 1, skull);", level)
        self.assertIn("skull_held = (uint8_t)(skull + 1u);", level)

    def test_skull_is_taken_by_the_action_button_not_by_walking(self):
        level, gameplay = read("src/level.c"), read("src/gameplay.c")
        # gameplay_collect_inventory (the walk-over path) skips a skull whole
        self.assertIn("if (!p->occupied || p->kind == GP_PICKUP_SKULL) continue;", gameplay)
        collect = gameplay[gameplay.index("int gameplay_collect_inventory("):gameplay.index("int gameplay_nearest_weapon(")]
        self.assertNotIn("GP_PICKUP_SKULL) {", collect.replace("p->kind == GP_PICKUP_SKULL) continue;", ""))
        # the level never handles a collected skull in the walk-over chain
        self.assertNotIn("k==GP_PICKUP_SKULL", level)
        self.assertNotIn("pickup.kind==GP_PICKUP_SKULL", level)
        self.assertIn("int gameplay_nearest_skull(", read("src/gameplay.h"))
        self.assertIn("int gameplay_take_skull(", read("src/gameplay.h"))
        # the action button path: after the weapon swap, same hold / latch as the swap, not in a cutscene, vehicle or while dead
        self.assertIn("if(update_weapon_swap_weapons(feet)) return;", level)
        self.assertIn("if(!skull_take_offer(feet)) reload_hold=0;", level)
        take = level[level.index("static int skull_take_offer(const float feet[3]) {"):level.index("static void update_weapon_swap(const float feet[3]) {")]
        self.assertIn("if(!skull_world_ok() || gameplay.player.dead || cinematic_on || player_vehicle>=0) return 0;", take)   # #474 (a6737ee4): the campaign_armed gate went, a10's unarmed cryo BSP takes a skull
        self.assertIn("if(reload_hold>0 && !swap_latched) {", take)   # a held button across a pause / cutscene (swap_latched is set there) takes nothing
        self.assertIn("gameplay_nearest_skull(&gameplay,feet,SKULL_TAKE_REACH,&combat_world)", take)
        # #276 (her reload / flashlight button): the tap window is SWAP_HOLD_TICKS with a skull or swap on offer (as before), CONTROLS_TAP_TIME only for a shared button with none;
        # the release of a press that took / dropped a skull is still no tap. Behaviour: test_skull_tap_behaviour_276 below compiles the function.
        self.assertIn("const int offer=swap_slot>=0 || skull_offer || skull_held;", level)
        self.assertIn("tap=reload_hold>0 && reload_hold<(offer || !reload_light_shared ? SWAP_HOLD_TICKS*GP_STEP : CONTROLS_TAP_TIME) && !swap_latched;", level)
        self.assertIn("return offer || reload_light_shared || swap_latched ? tap : held;", level)   # tap-on-release whenever a skull is on offer or in hand (Parity BACK 2026-11-06)
        # the shared button's flashlight hold never fires while it takes / holds / drops a skull or swaps
        self.assertIn("((co.pressed>>ACT_FLASHLIGHT)&1) && !(((co.held>>ACT_RELOAD)&1) && (swap_slot>=0 || skull_offer || skull_held || swap_latched || control_latch))", level)
        # menu / pause / cutscene exits latch the button
        self.assertGreaterEqual(level.count("swap_latched=1"), 3)

    @unittest.skipUnless(shutil.which("gcc"), "gcc unavailable")
    def test_skull_tap_behaviour_276(self):
        """Lead (b6 tests): the skull is still taken / dropped by the action button with #276's shared reload / flashlight button. level.c's reload_command, compiled
        as it is: with a skull on offer or in hand a short press (under SWAP_HOLD_TICKS) is a tap on release, a hold past it is none (the drop's), a latched press none;
        with nothing on offer a shared button taps under CONTROLS_TAP_TIME (0.3 s, the flashlight's hold) and an unshared one reloads while held, as OpenCE."""
        level = read("src/level.c")
        i = level.index("static int reload_command(int held,float dt) {")
        fn = level[i:level.index("\n}\n", i) + 3]
        harness = ("#include <stdio.h>\n#include <stdint.h>\n#define GP_STEP (1.0f / 30.0f)\n#define CONTROLS_TAP_TIME 0.3f\n#define SWAP_HOLD_TICKS 7\n"
                   "static int swap_slot=-1, skull_offer, skull_held; static float reload_hold; static uint8_t swap_latched, reload_light_shared;\n" + fn +
                   "static int press(int ticks, int latch) { int t=0; for (int k=0;k<ticks;k++) { if (latch) swap_latched=1; t|=reload_command(1,GP_STEP); } return reload_command(0,GP_STEP) | t << 1; }\n"
                   "int main(void) {\n"
                   "  reload_light_shared=1; skull_offer=1;\n"
                   "  printf(\"%d %d %d \", press(3,0), press(10,0), press(3,1));\n"   # offer: tap on release, a hold none, a latched press none; never while held
                   "  skull_offer=0; skull_held=1; printf(\"%d %d \", press(3,0), press(10,0));\n"
                   "  skull_held=0; printf(\"%d %d \", press(6,0), press(12,0));\n"   # shared, no offer: 0.2 s taps, 0.4 s is the flashlight's
                   "  reload_light_shared=0; printf(\"%d \", press(3,0));\n"        # unshared, no offer: reload while held (OpenCE)
                   "  skull_held=1; int d=0; for (int k=0;k<SWAP_HOLD_TICKS;k++) d|=reload_command(1,GP_STEP);\n"   # unshared, a skull in hand: the hold that drops it
                   "  swap_latched=1; skull_held=0; d|=reload_command(1,GP_STEP)<<1; d|=reload_command(0,GP_STEP)<<2;\n"   # dropped: nothing on offer, still held one frame, then let go
                   "  printf(\"%d\\n\", d);\n"   # no reload on any of them
                   "  return 0;\n}\n")
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "tap.c", Path(tmp) / "tap.exe"
            src.write_text(harness, encoding="utf-8")
            subprocess.run(["gcc", "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True, capture_output=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual(out, ["1", "0", "0", "1", "0", "1", "0", "2", "0"])

    def test_skull_model_is_the_map_paks_ball(self):
        level = read("src/level.c")
        self.assertIn('named_tag("edom", "weapons' + chr(92) * 2 + 'ball' + chr(92) * 2 + 'ball")', level)   # the model tag, found like mp_art_rows
        start = level.index("static uint32_t skull_art_row(const uint32_t *table, uint32_t mcount, uint8_t *row) {")
        row = level[start:level.index(chr(10) + "}" + chr(10), start)]
        self.assertIn("!ff_pak_has(table, mcount, tag)", row)   # a map without the pak entry keeps the glint
        self.assertIn("SKULL_ART_PARK_Z", row)
        self.assertIn("if (skull_art_wanted()) {", level)   # the parked row only when this BSP has a skull place
        self.assertIn("(skull_art_tag != UINT32_MAX ? SKULL_ART_PLACE : 0)", level)
        self.assertIn("    skull_art_sync();   /* #33", level)
        self.assertIn("if (!skull_world_ok() || cinematic_on) return;\n    if (skull_art_tag == UINT32_MAX) { skull_unseen_drop(); return; }", level)   # #474: no model on the map, no skull held
        self.assertIn("(p->id >> 24) == 0x54u) skull_art_put(p->pos, spin);", level)   # a dropped skull is drawn from the pool
        self.assertIn("!skull_free(s->skull)) continue;" + chr(10) + "        skull_art_put(s->pos, spin);", level)   # a place only while the skull lies there
        self.assertIn("#define SKULL_ART_SCALE 2.0f", level)
        self.assertIn("if (skull_art_used >= SKULL_ART_PLACE || placement_count >= placement_capacity) return 0;", level)   # a per-frame cap on the 4 reserved slots (Parity)
        self.assertIn("    skull_art_used = 0;" + chr(10) + "    const float spin", level)   # reset each frame
        self.assertIn("const float spin = (float)(gameplay.tick % 300u) * (6.2831853f / 300.0f);", level)   # one turn in 300 ticks = 10 s = 6 rpm (Gouache: under 10 rpm)
        sync = level[level.index("static void skull_art_sync(void) {"):]
        sync = sync[:sync.index(chr(10) + "}" + chr(10))]
        self.assertNotIn("shz_sinf", sync)   # no bob
        self.assertNotIn("emit_glow_quad", sync)   # no glow
        self.assertIn("skull_art_put(s->pos, spin);", sync)   # the place's own position, no rise
        self.assertIn("if (!campaign_mode || firefight_mode || mp_mode) return 0;", level)   # campaign only

    def test_prompt_words_are_gouaches(self):
        hud = read("src/hud_game.c")
        self.assertIn('skull_drop_prompt ? "Hold " : "Press "', hud)
        self.assertIn('" to %s the %s skull", skull_drop_prompt ? "put down" : "pick up", skull_name', hud)   # "put down", not "drop": drop reads like losing it
        self.assertIn("top right of the picture", read("docs/CONTROLS.md"))   # the toast; SAVING is the bottom right corner

    def test_held_skull_melee_drop_and_revert(self):
        level = read("src/level.c")
        # the blow is the ball's own (OpenCE weapons ball melee: jpt 80, 28 frames, key frame 6), not an invented multiple of the gun's
        self.assertNotIn("SKULL_MELEE_SCALE", level)
        self.assertNotIn("held_blow", level)
        self.assertIn(".damage_min = 80.0f, .damage_lo = 80.0f, .damage_hi = 80.0f,", level)
        self.assertIn(".fp_ticks = 28, .key_frame = 6", level)
        blow = level[level.index("static void player_melee_blow(void) {"):level.index("if(r.device>=0) devices_melee_open")]
        self.assertIn("const wpn_melee_t *m=SKULL_IN_HAND() ? &skull_melee : BALL_IN_HAND() ? &ball_melee : weapon_melee(weapon.kind);", blow)   # the campaign skull its own blow (skull bundle 2026-11-14), the Oddball ball OpenCE's
        self.assertIn("#define BALL_IN_HAND() ((skull_held && skull_world_ok() && skull_art_model >= 0) || MP_BALL_HELD())", level)
        self.assertIn("weapon_melee_begin_with(&weapon,zoom_level>=0,SKULL_IN_HAND() ? &skull_melee : &ball_melee) : weapon_melee_begin(&weapon,zoom_level>=0)", level)
        self.assertIn("(!MP_CARRYING() || MP_BALL_HELD())", level)   # the flag refuses a melee, the ball does not (CE ball tag: prevents melee not set)
        throw = level[level.index("if(((co.pressed>>ACT_GRENADE)&1)"):]
        throw = throw[:throw.index(" && player_throw_begin())")]
        self.assertIn("&& !MP_CARRYING() &&", throw)   # the grenade refusal stays for the Oddball ball and the flag (CE bit 6); the campaign skull throws (her design 2026-11-14)
        self.assertIn("&& (gameplay.player.grenades || gameplay.player.plasma_grenades) &&", throw)
        hold = "!(reload_light_shared && ((co.held>>ACT_RELOAD)&1) && (swap_slot>=0 || skull_offer || skull_held || swap_latched || control_latch))"
        self.assertIn(hold, throw)   # #516: holding RELOAD to swap or pick up (a held skull included) is not a throw
        self.assertNotIn("skull_held", throw.replace(hold, ""))   # outside that hold a held skull refuses no throw of its own
        self.assertIn("if(skull_held && gameplay.player.dead) skull_drop(feet);", level)   # death drops it
        entry = level[level.index("    if (skull_held && !skull_head_start()) {   /* #33: a seat is not on foot"):]
        self.assertLess(entry.index("skull_drop(stood);"), entry.index("player_vehicle = vi; player_seat = seat;"))   # entering a vehicle puts the skull down first
        self.assertIn("if(reload_hold>=SWAP_HOLD_TICKS*GP_STEP) { swap_latched=1; skull_drop(feet); hud_game_skull_prompt(NULL,0); }", level)   # the held button drops it
        # F-SKULL-CARRY: carried player state. A load inside the map (BSP switch, scene, scene return, revert) keeps it; another map or a non-campaign load puts it back
        self.assertIn("if(!campaign_mode || (int)skull_carry_map!=(int)map_current()) { skull_held=0;skull_two=0; }", level)
        self.assertIn("skull_carry_map = (int8_t)map_current();", level[level.index("static void skull_taken(unsigned skull) {"):])   # the map it was taken on
        self.assertIn("checkpoint.skull_held=skull_held;", level)                                  # a checkpoint saves it
        self.assertIn("skull_held=checkpoint.skull_held;skull_two=0;gameplay_skull_grenades_clear();if(skull_held) skull_carry_map=(int8_t)map_current();", level)   # a revert gives it back in hand
        self.assertIn("checkpoint.hud_blink=s->hud_blink;checkpoint.skull_held=0;", level)         # a saved game (Continue) starts with it at its place
        restore = level[level.index("static int restore_checkpoint(void) {"):]
        self.assertIn("skull_held=checkpoint.skull_held;", restore[:restore.index("\n}\n")])
        load = level[level.index("reload_scene:"):]
        self.assertLess(load.index("skull_carry_map!=(int)map_current()) { skull_held=0;skull_two=0; }"), load.index("load_assets_chief2(name)"))
        # Parity: a fresh start (New Game, Continue, RESTART LEVEL = status 5 with no checkpoint) runs campaign_begin_state and puts it back; BSP switches and scenes never run it
        begin = level[level.index("static int campaign_begin_state(unsigned difficulty) {"):]
        self.assertIn("skull_held=0;skull_two=0;skull_carry_map=-1;", begin[:begin.index("\n}\n")])
        self.assertIn("if(action==14) { checkpoint_valid=0;", level)   # RESTART LEVEL drops the checkpoint, so restore_checkpoint fails into campaign_begin_state
        self.assertNotIn("skull_held=0;skull_carry_map=-1;", level[level.index("full_start:"):level.index("reload_scene:")])   # status 2 / 3 re-enter here: the skull stays in hand
        self.assertIn("static int skull_free(unsigned skull) {", level)
        self.assertIn("#define SKULL_DROP_ID(skull, serial) (0x54000000u", level)
        # her FINAL word 2026-11-06: the held skull (right hand, it bashes) stops the gun and nothing else: no slow walk, grenades and reload stay
        self.assertIn("#define SKULL_NO_FIRE() (skull_held && skull_world_ok() && skull_art_model >= 0 && player_vehicle < 0)", level)   # a seat is exempt: a full pool keeps the skull held through a vehicle entry and a gunner seat must still fire (Parity note B)
        self.assertIn("&& !gthrow_busy(&player_throw) && !MP_CARRYING() && !SKULL_NO_FIRE();", level)   # the one fire gate (fire_held feeds weapon_update)
        self.assertEqual(level.count("SKULL_NO_FIRE()"), 5)   # the definition, that gate, since #331 the weapon switch, and the skull bundle's skull_held_apply and run speed (test_skull_bundle.py); the grenade throw is free again (her design 2026-11-14)
        self.assertNotIn("SKULL_CARRY_SPEED", level)   # the slow walk idea is dropped
        grenade = level[level.index("if(((co.pressed>>ACT_GRENADE)&1) &&"):]
        self.assertNotIn("SKULL_NO_FIRE()", grenade[:300])   # her design 2026-11-14 (Lead ruling, DEPARTURE over the OpenCE ball flags): the campaign skull throws grenades, as her 11-06 word; #331 had blocked it
        self.assertIn("!MP_CARRYING()", grenade[:300])       # the Oddball ball (and the flag) in a match keep OpenCE's block

    def test_held_skull_is_drawn_in_the_right_hand(self):
        level, weapon = read("src/level.c"), read("src/weapon.c")
        self.assertIn("static inline int skull_hand_view(void) { return skull_held && skull_world_ok() && skull_art_model >= 0; }", level)   # no model: the gun stays, fire still blocked
        draw = level[level.index("static void draw_viewmodel(int translucent) {"):level.index("/* ---- weapon/impact/explosion particles")]
        self.assertIn("const int skull = skull_hand_view();", draw)
        self.assertIn("if (!skull) {\n            viewmodel_env(viewmodel, &pl, light);", draw.replace("\r\n", "\n"))   # the skull replaces the gun, the arms stay (F-SKULL-HELD-FIX #39)
        self.assertIn("if (skull) skull_hand_draw(arms, translucent, light);", draw)
        self.assertIn("} else if (skull) skull_hand_draw(0, translucent, light);", draw)   # no rig: the screen spot and its arc
        draw = level[level.index("static void skull_hand_draw(int arms, int translucent, const objlight_lighting_t *light) {"):level.index("static void draw_viewmodel(int translucent) {")]
        self.assertIn("build_ctx(sk, &spl, NULL, light);", draw)   # a clean placement (memset): the tint / colour prepares read its actor
        self.assertIn("memset(&spl, 0, sizeof(spl));", draw)
        self.assertIn("const int grip = arms && skull_hand_grip(hand);\n    if (grip) skull_hand_at(&spl, sk, hand);", draw.replace("\r\n", "\n"))   # the skull rides the grip of the posed rig
        # world skull light option B (Gouache passed): floor 0.45 of the bone + rim (1 - N.V)^2 x 0.6, the skull model only
        self.assertIn("#define SKULL_LIGHT_FLOOR 0.45f", level)
        self.assertIn("#define SKULL_LIGHT_RIM 0.6f", level)
        self.assertIn("const float t = 1.0f - shz_saturatef(shz_vec3_dot(nv, to_eye)), rim = rim_k * t * t;", level)
        self.assertIn("if (skull_art_model >= 0 && m == &models[skull_art_model] && mode != PV_FLAT && !c->skinned) skull_part_vertices(src, vertex_count);", level)
        self.assertIn("draw_tier = hero_tier;\n    viewmodel_env(sk, &spl, light);", draw.replace("\r\n", "\n"))
        grip = level[level.index("static int skull_hand_grip(float local[3]) {"):][:900]
        self.assertIn('model_marker(viewmodel, "primary trigger", 0, &node, &marker)', grip)
        place = level[level.index("static void skull_hand_place(placement_t *pl, const model_t *m) {"):level.index("static void skull_hand_place(placement_t *pl, const model_t *m) {") + 2200]
        self.assertIn("weapon.melee_elapsed", place)          # the arc follows the swing's own tick
        self.assertIn("e < 6.0f", place)                       # the strike takes CE's key frame 6
        self.assertIn("#define SKULL_ARC_TICKS 11.0f", level)   # the drawn arc is back at rest in 11 ticks (367 ms, Gouache: under 400); the swing and the blow stay on CE's 28 frames
        self.assertIn("#define SKULL_HAND_X 160.0f", level)     # Gouache: centre 1/4 in from the right edge, 1/3 up from the bottom (640x480), never over the centre
        self.assertIn("#define SKULL_HAND_Y (-80.0f)", level)
        self.assertIn("#define SKULL_HAND_SPAN 322.0f", level)   # 67 % of the screen height, the face about 234 x 256 px (#396, her b2: 2.3x of 140; Gouache KEEP, same spot)
        self.assertIn("pl->scale = SKULL_HAND_SPAN * k /", place)  # the scale is worked from the model's own bounds, not a fixed number
        self.assertNotIn("SKULL_HAND_SCALE", level)
        self.assertNotIn("gameplay.tick", place)               # no bob, no spin
        self.assertIn("if(fp_ready) fp_message(&fp,FP_MSG_MELEE);", level)   # F-SKULL-HELD-FIX: the weapon's melee clip swings the arms, the skull rides the grip (the arc only without a rig)
        self.assertIn("(!campaign_armed || player_vehicle >= 0 || skull_hand_view()) && !player_seat_fire ? -1", level)   # no ammo
        self.assertIn("if (skull_hand_view()) f.seat_no_crosshair = 1;", level)                                         # no reticle
        self.assertIn("if (skull_hand_view() && player_vehicle < 0 && !f.reloading) f.grenade_hidden = 0;", level)       # grenades still show
        self.assertIn("{ skull_held=0;skull_two=0;skull_drop_seen=1;viewmodel_init(); }", level)                                                       # the gun view comes back on a put down
        self.assertIn("int weapon_melee_begin_with(weapon_t *w, int zoomed, const wpn_melee_t *m)", weapon)
        self.assertIn("if (!own && ((d->flags & WPN_FLAG_PREVENTS_MELEE)", weapon)   # the gun's flags do not gate the ball's blow

    def test_oddball_traits_follow_ce(self):
        level, gameplay, header = read("src/level.c"), read("src/gameplay.c"), read("src/gameplay.h")
        self.assertIn("float (*trait_scale)(void *user, int victim, int attacker);", header)
        self.assertIn("if (mp_match->trait_scale) total *= mp_match->trait_scale(mp_match->user, body, d->attacker);", gameplay)
        fn = level[level.index("static float mp_level_trait_scale(void *user, int victim, int attacker) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("== MP_TRAIT_EXTRA_DAMAGE) scale *= 1.5f;", fn)        # game_engine.c:7919-7922
        self.assertIn("== MP_TRAIT_DAMAGE_RESISTANT) scale *= 0.5f;", fn)     # game_engine.c:7924-7927
        self.assertIn("r->match.hook.trait_scale = mp_level_trait_scale;", level)

    def test_effects_sit_behind_the_one_gate(self):
        level, gameplay, weapon = read("src/level.c"), read("src/gameplay.c"), read("src/weapon.c")
        self.assertIn("static inline int skull_world_ok(void) { return campaign_mode && !firefight_mode && !mp_mode && !cinema_mode; }", level)
        self.assertIn("static inline int skull_on(unsigned skull) { return skull_world_ok() && ((profile.p.skulls_selected | (skull_all_on() ? PRF_SKULL_MASK : 0u)) & PRF_SKULL_SHIPPED) >> skull & 1u; }", level)   # #473: + ALL SKULLS
        self.assertIn("enum { SKULL_BANDANNA = 0, SKULL_GRUNT = 1, SKULL_SPOILS = 2, SKULL_MYTHIC = 3, SKULL_BOOM = 4, SKULL_FAMINE = 5, SKULL_PINATA = 6 };", level)
        self.assertIn("gameplay_set_skulls((skull_on(SKULL_MYTHIC) ? GP_SKULL_MYTHIC : 0u) | (skull_on(SKULL_BOOM) ? GP_SKULL_BOOM : 0u) | (skull_grenade_mode() ? GP_SKULL_GRENADE : 0u));", level)
        self.assertEqual(level.count("skull_frame();"), 2)   # video_apply_options (before the first spawn) and the top of each gameplay update
        self.assertIn("if (!skull_on(SKULL_BANDANNA) || gameplay.player.dead) return;", level)
        self.assertIn("weapon_bandanna_refill(&weapon);", level)
        self.assertIn("if(skull_on(SKULL_FAMINE)) { loaded/=2u; reserve/=2u; if(battery) age_q=255u-(255u-age_q)/2u; }", level)
        self.assertIn("(unsigned)dead->grenades/2u", level)
        self.assertIn("skull_mask & GP_SKULL_MYTHIC) && enemy && (a->kind == GP_GRUNT || a->kind == GP_JACKAL || a->kind == GP_ELITE)", gameplay)
        self.assertIn("if ((skull_mask & GP_SKULL_BOOM) || area_skull) { cutoff *= 2.0f; falloff *= 2.0f; }", gameplay)
        self.assertIn("skull_mask = mask & (GP_SKULL_MYTHIC | GP_SKULL_BOOM | GP_SKULL_GRENADE);", gameplay)
        self.assertIn("void weapon_bandanna_refill(weapon_t *w) {", weapon)
        # a skull on never costs the match, FIREFIGHT or OUTPOST anything: skull_world_ok is the only way in
        for needle in ("skull_on(SKULL_", "skull_markers_draw();"):
            self.assertIn(needle, level)
        self.assertNotIn("skulls_selected", gameplay)   # the core never reads the profile: the level passes a mask

    def test_grunt_birthday_party_follows_the_profile(self):
        level, settings = read("src/level.c"), read("src/settings.c")
        self.assertIn("static inline int skull_party_on(void) { return skull_on(SKULL_GRUNT) || (skull_option && menu_dev_image && skull_world_ok()); }", level)
        self.assertIn("dead->kind==GP_GRUNT && (dead->death_flags&GP_HITF_KILLED_INSTANTLY) && dead->death_source==-1", level)   # headshot rule unchanged
        self.assertIn("m->video.skull_party = 0;", settings)   # HALOCFG byte 327 bit 7 retired: the reader ignores it
        self.assertNotIn("skull_party << 7", settings)

    def test_pinata_melee_drop(self):
        level = read("src/level.c")
        hook = level[level.index("if(dead && skull_on(SKULL_PINATA)"):]
        hook = hook[:hook.index(chr(10) + "    }" + chr(10))]
        self.assertIn("dead->death_kind==GP_HIT_MELEE && dead->death_source==-1", hook)   # the player's melee only
        for kind in ("GP_GRUNT", "GP_JACKAL", "GP_ELITE", "GP_HUNTER"):
            self.assertIn("dead->kind==%s" % kind, hook)
        self.assertIn("!cinematic_on", hook)
        self.assertIn("gameplay_spawn_pickup(&gameplay,0x40000u+id,0,GP_PICKUP_GRENADE+1,1,ppos);", hook)   # one plasma grenade, the existing pickup spawn

    def test_pinata_glow_is_the_cortana_rainbow(self):
        level, glow = read("src/level.c"), read("src/pinata_glow.h")
        self.assertIn('#include "pinata_glow.h"', level)
        self.assertIn("skull_on(SKULL_PINATA) ? pinata_rgb(gameplay.tick, (uint32_t)i) : energy_shot_rgb(", level)   # OFF keeps the white / blue glow
        floor = level[level.index("static void pinata_floor_glows(void) {"):]
        self.assertIn("pinata_rgb(gameplay.tick, (uint32_t)i)", floor[:floor.index(chr(10) + "}" + chr(10))])
        self.assertIn("pinata_floor_glows();", level)
        for hue in ("0xff, 0x4a, 0x4a", "0xff, 0x94, 0x38", "0xf0, 0xd8, 0x40", "0x4a, 0xde, 0x6a", "0x3a, 0xb3, 0xff", "0x52, 0x70, 0xff", "0xa4, 0x66, 0xff", "0xff, 0x52, 0xc4"):
            self.assertIn(hue, glow)
        self.assertIn("#define PINATA_CYCLE_TICKS 48u", glow)   # 1.6 s at 30 ticks

    def test_the_words_are_gouaches(self):
        draw = read("src/menu_draw.c")
        for text in ("Skulls you have found. Switch them on.", "Ammo and grenades never run out.", "Grunts, Jackals and Elites take twice as much to kill.", "Explosions reach twice as far.",
                     "Dropped weapons hold half their ammo.", "Skulls on, achievements off.", "Grunt headshots burst into confetti and cheers.", "Melee kills drop a plasma grenade that shifts colour."):
            self.assertIn('"%s"' % text, draw)
        self.assertIn("Skulls on, achievements off.", read("docs/GAME_GUIDE.md"))

    def test_marker_is_cheap_and_in_the_translucent_pass(self):
        level = read("src/level.c")
        self.assertIn("if (!skull_world_ok() || cinematic_on || verts_left <= 20 || !fx_sheet_ready(FX_SHEET_FLASH) || skull_art_model >= 0) return;", level)   # the model stands in for the glint
        self.assertEqual(level[level.index("static void skull_markers_draw(void) {"):level.index("The sentinels' beams (src/sentinel_beam.h;")].count("emit_glow_quad("), 2)   # a halo and a core, no arms (Gouache)
        self.assertLess(level.index("skull_markers_draw();   /* #33"), level.index("PROFILE_JOB(FP_FX, FX_TIMED(2, draw_sentinel_beams()));"))


if __name__ == "__main__":
    unittest.main()
