"""Guest application with real gameplay storage/clock and platform lifecycle stubs.

This does not establish animation, interpolation, prediction, or emulator play.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(source, signature):
    start = source.index(signature)
    while source.index(";", start) < source.index("{", start):
        start = source.index(signature, start + 1)
    return source[start:source.index("\n}\n", start) + 3]


class GuestState(unittest.TestCase):
    def test_own_shot_pin(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        apply = function(level, "static void mp_level_guest_apply(")
        self.assertIn("mp_guest_own_shot(&weapon, shot_kind, shot_mag, shot_heat, r->online.guest_selected, (int8_t)local->weapon, new_life)", apply)
        self.assertEqual(level.count("mp_level_guest_own_shot()"), 1)   # only the guest's SNAP apply calls it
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
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"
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
        for file in ("src/level.c", "src/gameplay.c", "src/gameplay.h"):
            # level.c: held to upstream 42c8435a, whose campaign commits the merge takes.
            # gameplay.c: a1fbd825 (#348 spawn clears the unstick walk, after e4f54f39 / b005d413 #256); gameplay.h: e4f54f39 (#256 state out of gameplay_t).
            baseline = {"src/level.c": "8f4914d0", "src/gameplay.c": "a1fbd825", "src/gameplay.h": "e4f54f39"}.get(file, "b005d413")   # newest commit that changed this file's campaign tokens (level.c: 8f4914d0 FISHING ROD (EXP) #351, c6404c0f Classic + Mouse #347, 437a6f48 Effects floor #354, 5032fa31 loader hardening, 219ded28 GODRAYS sun share #352, 959ad9a6 Hunter cannons #350, e4f54f39 unstick statics #256, 417ced23 crossplay_text.h out of net/, adc98d6f sky DCMD table checks, 58a6efbb crossplay wording; then 1edd3266 held skull on the oddball arm set #331 (06e2145c QAUNIT caps and 97c0e887 postgame cap after it are diag / MP only: tokens equal), 4569eb5e VRAMMAP diag #340, f4f3c6cb glass matcap cap #189, 53ee9ea4 toast tick #261, dacba25d glass lazy reserve, 072e00c1 pod bay #343, b005d413 unstick #256 (also gameplay.c / .h), 4e09c3b7 held skull #331, e60a97fd d20 stranded kill #290, 190c2c54 glass veil #255, 2b90fe90 chat orders #342; then: 5df9c37e cutscene floor 80 #337, d9cbb056 cutscene dynamic LOD #337, 8add570c effects VRAM gate #336, 285ef052 defaults + PVR vignette #333, 28967ea2 skull gate diag #331, f8e182a8 HUD language atlas + firefight lookup #327, f967f25d outpost lookup O2 #327, 7fec96ab tag text + font stage #327, b75bec89 outpost table + PT v5 #327, f055f385 language tables hooks #327, 8d685660 subtitle reader and draw #327, 1d75f85c Russian table + language row #327, 731de0c7 super XFAR runtime #265, e659db23 Balanced near set Flood + Jackal follow grunts #304, db2e764e localisation string table T(ID), 3f424bfa #297 dead Banshee refuses record_play / #284 exit pill test, 6e42ff27 #311 cutscene lights follow OBJECT LIGHTING, 312da97a character LOD distance #321, d7c5dd0b cutscene dynamic lights #318, 9c1c1b3e Flood captain keeps its position after the fade #288, bca7e133 STACK PEAK row #132 (PARITYTEST only), 34241fee Warthog lamp switch #276 and daceb54b smooth #308 and bae72da6 indoor fog VOID #312 and b7bc9495 menu / presets / effects tier #307 #311, 220c9923 CAMERA grade quads #307, d91332c8 box clip + feather + torch double-scale fix + SH4DER perf #132 #303 #306, 9de6ddf1 grass texture #302, 24e00620 grass ring #302, 3b264f05 render_world hot tag #303, ae97a535 SH4DER compile gate #303, ef6e6c02 LENS tab step 5 #303, 001360bf CA TAA rows step 4 #303, 440a8ee7 SH4FTS row step 3 #303, 8a802511 SH4DER rows step 2 #303, 1505c148 ICE guard thruster_cast, 49909898 torch carve wide + rows #293, 29bc029d flashlight carry BSP #300, 084e695a serial gate rows, 083ff84a a30 ocean opaque #296, a2061145 x20 object lights #294 ext, b0df6479 banshee contrail thrust #298, 0aa13b83 sky warp #296, 4a0df144 d20 world-relative #288, 852d3b99 torch dark #293, d722416b cutscene simple lights #294, 57502bff flashlight default SPOT C #295, 383f5f00 hangar load #289, b9332697 script destroy #286, 5ebed66a lights two #282, 5e1c104f exit cab #284, 4314e137 direct render fx #278, 3a0b8c0c baseless senv #270, 7425d823 lamp follow scenes #253, 386d502a torch tuning rows #275, b256e463 holo preload #279, c867ef5d torch #275, ba004638 look diag blend #266, 2c7d108d auto flashlight removed #276, e9acaf18 flashlight toggle #276, c041b458 time-step exp #273, b7232baf wraith lob #272, de2c425e c40 banshee gate #267, 01ee4e08 vram check #263, 00fa2ff9 a10 unfreeze, 02c02f68 a10 scene machines, bfd022b5 cold scene machines #269, cece2ff2 cine lamps #268, 6a7d0aa7 lamp ride moving #270, 0d18ffce look square #266, e8a29549 pop-up layer, 4e3e631c achievement toast hold, 6fbfcae3 dynamic light fade, a0d0ea1c baton glow, 1fcaa9ad prison door add glow, fb5f6fa1 generator shield red, 585da185 generator shield add glow, 4c9349e9 alert lamp + e4769dd2 light modes, b9f8657f bridge glass 0.6, 4388c2ae bridge glass pane level, d7b5feb5 Jackal two-tier pick, d0ffd260 character_hidden scenery rays, fffec036 flashlight look, the lamb2k PR merges and #237 #244, 2e8e3ff5 code beauty, 2cc81ecf flashlight tune v3, 1f6a4206 MP throw, 4572be51 dead defines, 2cb25dcf LEVEL_COLD, 7f481744 LEVEL_COLD off level_gallery); move it forward when a campaign-visible commit lands
            old = subprocess.check_output(["git", "show", f"{baseline}:{file}"], cwd=ROOT).decode("utf-8")
            new = (ROOT / file).read_text(encoding="utf-8")
            # #82 moves danger to spare actor flags without changing behavior or layout.
            if file == "src/gameplay.c":
                old = old.replace("(a->ai_flags & GP_AI_DANGER)", "(a->flags & GP_ACTOR_DANGER)")
            outputs = []
            for text in (old, new):
                # Preprocess project conditionals without platform headers. Same
                # input macros on both sides; compare all resulting C tokens.
                text = re.sub(r"^\s*#\s*include\b[^\n]*", "", text, flags=re.MULTILINE)
                out = subprocess.run([cc, "-E", "-P", "-x", "c", "-DDCE_MULTIPLAYER=0", "-"],
                    input=text, capture_output=True, text=True, cwd=ROOT)
                self.assertEqual(out.returncode, 0, out.stderr)
                outputs.append(out.stdout.split())
            self.assertEqual(outputs[0], outputs[1], f"{file}: its campaign tokens (DCE_MULTIPLAYER=0) differ from {baseline}. This guards that multiplayer work leaves the campaign build as it was. "
                             "A campaign commit that changes them on purpose moves `baseline` to ITSELF in the same commit (git log --format=%h -- <file>: the newest one that changed campaign tokens).")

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
    unittest.main()
