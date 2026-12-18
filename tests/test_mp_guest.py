"""Guest application with real gameplay storage/clock and platform lifecycle stubs.

This does not establish animation, interpolation, prediction, or emulator play.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(source, signature):
    start = source.index(signature)
    while source.index(";", start) < source.index("{", start):
        start = source.index(signature, start + 1)
    return source[start:source.index("\n}\n", start) + 3]


# The campaign files whose preprocessed tokens (DCE_MULTIPLAYER=0) must equal the commit named here: multiplayer work must leave the campaign build as it was.
# Each hash is the newest commit that changed that file's campaign tokens (python tests/test_mp_guest.py baseline). Newest first:
#   level.c: 9c96f53e b29b (SHADOW MAP removed), f4363939 b28b (#491 DCAI alignment, level.c guards, #492 AUD rows), 391f9d05 b28 (SHADOW MAP HIGH Route B, log rows, DEV_OVERLAYS gating, #490 rows and z step), 8c787ce6 b7 (screen filter header, lighting sync, crash screen), f6ae92cc b6 (#426-#438: ally LOD, scene title, lighting, crumbs), 8ea31d3e ja_glyphs_frame() (#418), 7c3eea78 languages + lang_mission / ja_level_glyphs_open (language lock), 6197dc20 #413 ff_nav_resident / ff_nav_load(piece) (Firefight arena walk graph); crossplay E, D, A, C, B, F change no campaign token (0 hunks each, checked 2026-11-17), before them 99e36b62 TRSPLIT + tyre matcap #378, 3de40603 weapon diag #371, c46c64e7 exit spot #377, edb279fa chief mask preload #372, f048412c toast stable #369, da59fa87 travel LOD #373, 58540463 skull bundle, 461a1658 bridge chairs #365, 0c876bcb scripted screen tint #364, eda91cdc scripted sound loops #363b, 8f4914d0 FISHING ROD (EXP) #351, c6404c0f Classic + Mouse #347, 437a6f48 Effects floor #354, 5032fa31 loader hardening, 219ded28 GODRAYS sun share #352,
#            959ad9a6 Hunter cannons #350, e4f54f39 unstick statics #256, 417ced23 crossplay_text.h out of net/, adc98d6f sky DCMD table checks, 58a6efbb crossplay wording, 1edd3266 held skull
#   gameplay.c / gameplay.h: 453c7bda ally betrayal rules #358; before it gameplay.c a1fbd825 (#348 spawn clears the unstick walk), gameplay.h e4f54f39 (#256 state out of gameplay_t),
#            both after b005d413 unstick rule #256
#   gameplay.c / gameplay.h 4c6998b1: #385 grenade thrown from the left hand (gren hand_set / hand[3]); campaign only in effect, MP state shape grows the same 384 B
#   level.c 26 campaign-token steps after b95f50fd (ocean, sky, torch, bump, grenades, AI, BSP chunks, disc heal; e8ec35aa #450 and ff9ab7e7 and d69c6b34 are MP / menu edits with campaign behaviour unchanged): newest moved to 03e599f9.
#   gameplay.c / gameplay.h: f52e3472 F-AI-RATE-TIER phase 1 (her order, campaign enemy walk steps).
#   level.c b14946e7: the full-suite series (sky eye uses the shaken view F-VIEW-SHAKE D2, #470 grenade lights / fire quad, SH4ZAM conversions, disc heal probe routed); newest moved to b14946e7.
#   level.c 1a1450eb: Spoils faction helper (gameplay_faction_of_team, same behaviour); before it 3e273a31: F-PERF-MARKS (PERF_MARKS macros, same code at the default); before it 900e01c6: Spoils P2 + P3 (per-actor weapon swap, sword Elite frag; campaign only, skull-gated); before it 40513043 / gameplay.c, gameplay.h 8fab0df8: #473 skull series (HEAD START, Two Heads, skull grenade: contact detonation, 2x radius, 0.75 damage, no AI danger, boom-skull sound, VMU SK-n); campaign only in effect.
#   level.c 5e9b5d68: #474 skull on all maps (skull_art_wanted, skull_ram_row, PAL8 bank 0 skull upload, tex_pal8_bank); campaign only in effect (skull-gated); before it 1a1450eb.
#   level.c a7fe80c2: DEV_OVERLAYS flag + shadow map / vehicles / credits stack, campaign tokens; before it 5e9b5d68.
#   level.c 4e1333ed: b27 (the only level.c commit after 65a6a13e): the multi-pass NORMAL MAPS engine on c20 (torch_c_*, TORCH_BUMP builds), ocean grid block to the heap at the load (B0), MP / FIREFIGHT foot cones in video_live; campaign tokens change on purpose; before it 65a6a13e.
#   level.c 65a6a13e: #486 A2 cutscene foot-shadow hand-off (SH4DOW MAP: sl->band replaces the distance band in shmap_char_weight and the p == 0 draw, SHMAP_HAND_TO, camera-cut slot reset cam_cut_since, zero-intensity cone feet skipped); campaign look only; before it a0f7fda6 (Parity checked the whole diff).
#   level.c a0f7fda6: F-AI-HENS-EYES (gate line only, campaign + Firefight AI); before it 1a128a4b: F-AI-FAST-COLL (gate line only, campaign + Firefight AI); before it d03d11e4: F-ALLY-NEAR-SET (ally near set, campaign look); before it 2612afb3: F-HEAD-DEFAULTS (#480): seeded head pick for marines / crewman (perm_seed, perm_pick_*, region_permutation key); campaign only in effect (look); before it a7fe80c2: DEV_OVERLAYS flag + shadow map / vehicles / credits stack.
#   level.c 5d3b2e56: (A) water ripples / grass / snow removal (F-WATER-RIPPLES, F-NEAR-GROUND); before it, since d11d6c97: skull take unarmed (#474, a6737ee4) and NM final (adaptive BEST 2/3, upload-once tex_share, 5db13719); campaign look / VRAM only, MP state unchanged.
#   level.c bb5caa1b: (B) CA / TAA / FOCUS / AO / VISOR / SH4DER EYE and the #218 expo drive removed (F-SH4DER-PVR-303, F-EYE-ADAPT); campaign look only, MP state unchanged; before it 5d3b2e56. The Skull565 commit 0f6d6209 changes no campaign token.
#   level.c 7c7fb3d1: #498 The Library floor torch light layer (campaign tokens, level.o -15 B), with the MP-only goal waypoints and lift FX in the same commit (not campaign); before it bb5caa1b.
#   level.c 3302d37a: #504 MP_FB_OFF gates (token only: `!MP_FB_OFF` reads `!0` in the campaign, level.o byte-identical); before it 7c7fb3d1.
#   level.c 7f1438a1: #504 MP AA off gates (campaign token only, level.o byte-identical); before it 3302d37a.
#   level.c ed8b66f4: #506 rod port hooks (3 sites) + #505 no heartbeat in a cutscene (rumble_tick), campaign tokens, level.o campaign net small (Parity measured); before it 7f1438a1.
#   level.c, gameplay.c, gameplay.h 5e6bcae7: Halo 2 arms and Chief on campaign maps, gallery rows, body-recharge macro (campaign gameplay.o and weapon.o byte-identical); before it bd2a4e9b / 071014d3.
#   level.c 99b09431: #551 lang_level_open takes LANG_MODE_MULTIPLAYER behind mp_mode (token only, mp_mode is 0 in the campaign); before it 0fe2c085: #553 Y while dual wielding drops the left gun (dual state tokens; the campaign never holds two guns, behaviour unchanged); before it 5e6bcae7.
#   level.c a2007430: #578 the controls gallery shows Dual stick's own map (gallery_map, gallery_dual; campaign tokens, menu gallery only); before it 99b09431.
#   level.c e8114c71 (#591, #593): projectile tag effects and the particle pool rule, campaign tokens on purpose; before it 659e7dc5.
#   level.c 659e7dc5 (#596): the in-play texture reader, the RAM copy of the first-use pictures (tex_async.h) and the VMU save buffer from the heap, campaign tokens on purpose; with it ca2cb8e0 #583 desired[2] lost its const (token only, campaign level.o code the same); before it a2007430. HASH TO SET after the commit.
#   level.c, gameplay.c c8d64760: every memcpy, memmove and memset renamed to dce_memcpy, dce_memmove and dce_memset (campaign tokens on purpose, same behaviour); before it 917e06f3 / 5e6bcae7.
#   gameplay.c, gameplay.h 673feebe (#605): the infinite-grenade check is a campaign token that folds to 0 (campaign gameplay.o and level.o byte-identical); before them c8d64760 and 5e6bcae7.
#   level.c fcbf4638: texture copies by PVR DMA change the campaign's copy calls on purpose; before it c8d64760.
#   level.c, gameplay.c, gameplay.h be7354ab (#590): the Halo CE hit camera, campaign tokens on purpose; level.c then 93535741: the bot sword divide and the Wraith mortar format move out of the frame (campaign tokens); before them 4b7e538c / 673feebe.
#   level.c 6ce54fff (#590): the shock-wave camera and rumble, campaign tokens on purpose;
#   before it 93535741.
#   level.c 0df26d27: the level.c commits after 6ce54fff (8f503d95 to 0df26d27: disc prompt
#   reader stop, release rows, vehicle gun shake, NET LOG floor, frame divides, FIREFIGHT
#   wave plate) change campaign tokens on purpose; before them 6ce54fff.
#   level.c 9db3dc78 (#590): the charged plasma shot's camera kick, campaign tokens on purpose;
#   level.c 7d264ee9: larger matches (mp_character_small, placement_is_sxfar helpers outside the MP guard; campaign behaviour unchanged)
#   level.c afb07ef2: draw_preskin helper for far match characters (outside the MP guard; campaign behaviour unchanged)
#   level.c 4d74d1c8: verbose-only XPPORTAL diagnostic; one no-op call in the release build (portal_diag_row expands to nothing)
#   level.c 30456f72: detail structure grain pass, far draw distance in caves, the detail pass timing split (campaign change on purpose; mesh draw for props in campaign and bone meshes in multiplayer before it, 31377694)
#   before it 0df26d27.
#   gameplay.c, gameplay.h 0d1ae2a5 (#580): explosive props take damage on the host; the
#   vehicle info's pad becomes prop and the campaign owner loses its const (the commit says
#   campaign identical); before it be7354ab.
BASELINES = {"src/level.c": "30456f72", "src/gameplay.c": "09437eaf", "src/gameplay.h": "0d1ae2a5"}


def campaign_tokens(cc, text, file):
    """The C tokens of `text` preprocessed with DCE_MULTIPLAYER=0, platform includes dropped (same input macros on both sides)."""
    if file == "src/gameplay.c":   # #82 moves danger to spare actor flags without changing behavior or layout
        text = text.replace("(a->ai_flags & GP_AI_DANGER)", "(a->flags & GP_ACTOR_DANGER)")
    text = re.sub(r"^\s*#\s*include\b[^\n]*", "", text, flags=re.MULTILINE)
    out = subprocess.run([cc, "-E", "-P", "-x", "c", "-DDCE_MULTIPLAYER=0", "-"], input=text, capture_output=True, text=True, cwd=ROOT)
    if out.returncode:
        raise RuntimeError(out.stderr)
    return out.stdout.split()


def newest_token_change(cc, file, limit=40):
    """The newest commit of `file` whose campaign tokens equal the working tree's and whose parent's (the file's previous commit) differ; None when none within `limit` commits."""
    head = campaign_tokens(cc, (ROOT / file).read_text(encoding="utf-8"), file)
    commits = subprocess.check_output(["git", "log", "--format=%h", f"-{limit}", "--", file], cwd=ROOT).decode().split()
    found = None
    for commit in commits:
        text = subprocess.check_output(["git", "show", f"{commit}:{file}"], cwd=ROOT).decode("utf-8")
        if campaign_tokens(cc, text, file) != head:
            break
        found = commit
    return found


class GuestState(unittest.TestCase):
    def test_own_shot_pin(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        apply = function(level, "static void mp_level_guest_apply(")
        self.assertIn("mp_guest_own_shot(&weapon, shot_kind, shot_mag, shot_heat, r->online.guest_selected, (int8_t)local->weapon, new_life)", apply)
        self.assertEqual(level.count("mp_level_guest_own_shot()"), 2)   # the guest's SNAP apply, and the left gun's shot (#530) which shows it through the same function
        shot = function(level, "static void mp_level_guest_own_shot(")
        self.assertIn("sfx_play(t->effects[0].fire_sound, 220, 128)", shot)
        self.assertIn("fx_muzzle(&fx_pool, muzzle, !t->hitscan)", shot)
        self.assertIn("player_vehicle >= 0 && vehicles.v[player_vehicle].gunner == 0", shot)   # issue 29: a passenger's own weapon shows, a gun's does not twice
        self.assertNotIn("age", (ROOT / "src/mp_guest.h").read_text(encoding="utf-8").split("mp_guest_own_shot")[1].split("}")[0])

    def test_production_consumer_and_clock(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = level.index("/* Host: one per guest, slot p is remote[p - 1].")
        generated = level[start:level.index("} mp_online_t;", start) + len("} mp_online_t;")]
        generated += r'''
_Static_assert(sizeof(mp_online_t)<=sizeof(mp_nav_work_t),"a network match costs less than the bots' A* work");
typedef struct {mp_match_t match;mp_online_t online;float pitch[7];uint8_t ready,gren[7];uint16_t end_ticks;float bot_camo[7];gthrow_t gthrow[7];struct {uint8_t alive;float pos[3];} body[8];} mp_run_t;
static mp_run_t *mp_run;
static int death_cries;
static float cam[3];
#define mp_dv_voc(a,b,c,d) 0
#define mp_dv_unwire(c) 0
static void mp_deathvox_play(int p,int voc,const float at[3],int own) { (void)p;(void)voc;(void)at;(void)own; death_cries++; }
static void mp_level_guest_own_shot(void) { own_shots++; }
static void mp_level_guest_off_shot(void) { own_shots++; }
static int mp_level_bot_slot(int p) {
    int slot=mp_run->match.actor_of[p];
    return slot>=0 && gameplay.actors[slot].occupied && gameplay.actors[slot].state!=GP_DEAD ? slot : -1;
}
static int mp_level_bot_spawn(mp_run_t *r,int p,const mp_start_t *s) {
    if(fail_spawn) return -1;
    born_remote++;
    gameplay.actors[4+p]=(gameplay_actor_t){.id=(uint32_t)p-1u,.occupied=1,.state=GP_IDLE,.max_body=75,.max_shield=90};
    memcpy(gameplay.actors[4+p].pos,s->pos,12); mp_match_bind(&r->match,p,4+p); return 0;
}
static void mp_level_human_spawn(const mp_start_t *s) {
    born_local++; gameplay.player.dead=0;
    memcpy(gameplay.player_pos,s->pos,12); player_fall=0; player_grounded=0;
    mp_match_human_spawned(&mp_run->match);
}
'''
        begin = level.index("/* The guest's row on this host;")
        generated += level[begin:level.index('#include "vmu_leaderboard.h"', begin)]
        generated += function(level, "static int mp_level_guest(")
        generated += function(level, "static void mp_level_gone(")
        generated += function(level, "static int mp_level_guest_proxy(")
        generated += function(level, "static void mp_level_guest_damage(")
        generated += function(level, "static void mp_level_guest_apply(")
        for name in ("mp_level_remote_stun", "mp_level_remote_damage", "mp_level_receive", "mp_level_damage_send"):
            generated += function(level, f"static void {name}(")
        with tempfile.TemporaryDirectory(prefix="mp-guest-") as temp:
            directory = Path(temp)
            (directory / "mp_guest_generated.h").write_text(generated, encoding="utf-8")
            for fast in (False, True):
                flags = ["-Wno-unknown-attributes"] if clang else []
                if fast:
                    flags += ["-ffast-math"] + (["-Wno-nan-infinity-disabled"] if clang else [])
                exe = directory / f"guest-{int(fast)}.exe"
                build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-DDCE_MULTIPLAYER=1", "-Dmemalign(a,n)=malloc(n)", "-Isrc", f"-I{directory}", f"-I{sh4zam}",
                    "tests/mp_guest_test.c", "src/net/mp_net_vehicles.c", "src/gameplay.c", "src/collision.c", "-lm", "-o", str(exe)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS guest state:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")

    def test_campaign_preprocessed_identity(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        for file, baseline in BASELINES.items():
            old = subprocess.check_output(["git", "show", f"{baseline}:{file}"], cwd=ROOT).decode("utf-8")
            new = (ROOT / file).read_text(encoding="utf-8")
            self.assertEqual(campaign_tokens(cc, old, file), campaign_tokens(cc, new, file),
                             f"{file}: its campaign tokens (DCE_MULTIPLAYER=0) differ from {baseline}. This guards that multiplayer work leaves the campaign build as it was. "
                             "THE RULE: a commit that changes a campaign token of one of these files on purpose moves that file's entry in BASELINES (top of this test) to ITSELF, in the same commit "
                             "(a comment-only or MP-only change moves nothing). To find the entry now: `python tests/test_mp_guest.py baseline` prints, per file, the newest commit whose tokens equal "
                             "the working tree's and whose parent's differ; copy those hashes into BASELINES and add a short reason to the comment above it.")

    def test_guest_authority_boundaries(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for name in ("player_fall_damage", "weapon_drops_update", "update_weapon_swap_weapons",
                     "control_player_touch", "vehicles_frame", "ai_frame", "pickups_physics_frame", "actor_settle", "carrier_burst_flush", "autosave_frame"):
            body = function(level, f"static {'int' if name == 'update_weapon_swap_weapons' else 'void'} {name}(")
            self.assertIn("#if DCE_MULTIPLAYER\n    if (mp_level_guest())", body, name)
        self.assertIn("if (mp_level_guest()) return 0;", function(level, "static int campaign_events("))
        apply = function(level, "static void mp_level_guest_apply(")
        self.assertNotIn("mp_match_died", apply[apply.index("{"):])
        self.assertNotIn("mp_player_killed", apply)
        spawn = function(level, "static int mp_level_bot_spawn(")
        host_only = spawn[spawn.index("mp_remote_t *o = mp_level_remote(r, p);"):]
        self.assertIn("if (o) {", host_only)  # mp_level_remote is NULL on a guest
        for field in ("grenades", "plasma", "grenade_type"):
            write = f"r->online.authority.player[p].{field} ="
            self.assertEqual(spawn.count(write), 1)
            self.assertIn(write, host_only)  # guest spawn must retain its received inventory
        self.assertIn("mp_level_guest_apply(&fall_speed, &grounded)", level)
        self.assertIn("if (mp_level_guest()) gameplay_guest_own_body(&gameplay, dt, feet);", level)
        self.assertIn("if (mp_level_guest()) gameplay_update_guest(&gameplay, dt);", level)
        self.assertEqual(level.count("mp_level_guest() ? 0 :"), 2)  # weapon and melee updates
        for call in ("gthrow_busy(&player_throw)", "ACT_SWITCH_WEAPON", "campaign_armed && player_vehicle<0) {",
                     "VEH_ACT_FLIP_VEHICLE", "gameplay_collect_inventory"):
            self.assertRegex(level, r"if \(!mp_level_guest\(\)\)\n#endif\n[^\n]*" + re.escape(call))
        self.assertNotIn("network player simulation is not connected", level)


if __name__ == "__main__":
    if sys.argv[1:2] == ["baseline"]:   # the newest token-changing commit per file: the values for BASELINES
        for name in BASELINES:
            print(name, newest_token_change(shutil.which(os.environ.get("CC", "gcc")), name))
    else:
        unittest.main()
