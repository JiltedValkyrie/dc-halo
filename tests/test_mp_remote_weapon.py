"""Execute the remote weapon consumer with real weapon/gameplay code.

Synthetic tags and platform boundaries; no target, asset-load or runtime claim.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, name):
    start = re.search(r"^static (?:int|void) " + re.escape(name) + r"\([^;{]*\) \{", text, re.M).start()
    return text[start:text.index("\n}\n", start) + 3]


class RemoteWeapon(unittest.TestCase):
    def test_host_weapon_and_owner_damage(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.run([cc, "--version"], capture_output=True, text=True, check=True).stdout.lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        # The new host-only backstab bit must fit the existing damage scratch
        # padding. Compare layouts, not a platform-specific guessed byte count.
        gameplay = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        before = subprocess.check_output(["git", "show", "3840a9f4:src/gameplay.c"], cwd=ROOT).decode("utf-8")
        layouts = []
        for text, name in ((before, "damage_before_t"), (gameplay, "damage_after_t")):
            start = text.index("typedef struct {\n    float amount;")
            layouts.append(text[start:text.index("} dmg_t;", start) + len("} dmg_t;")].replace("} dmg_t;", f"}} {name};"))
        begin = level.index("/* Host: one per guest, slot p is remote[p - 1].")
        online = level[begin:level.index("} mp_online_t;", begin) + len("} mp_online_t;")]
        begin = level.index("/* The guest's row on this host;")
        helpers = level[begin:level.index('#include "vmu_leaderboard.h"', begin)]
        generated = "\n".join(layouts) + "\n" + online + """
_Static_assert(sizeof(damage_before_t)==sizeof(damage_after_t),"reuse damage scratch padding");
_Static_assert(sizeof(mp_online_t)<=sizeof(mp_nav_work_t),"a network match costs less than the bots' A* work");
#include "mp_camo.h"
typedef struct {mp_match_t match;mp_online_t online;float pitch[7];gthrow_t gthrow[7];uint8_t gren[7];uint32_t model_tag;float camo_ding[WPN_TYPES];float bot_camo[7];uint8_t bot_camo_cause[7];} mp_run_t;   /* #68: a guest's shot dings its camo, as a bot's */
static mp_run_t *mp_run;
static mp_kit_t mp_kit(void) { return mp_kit_of(NULL); }   /* the Halo CE kit: the test builds no map */
static void mp_level_remote_move(mp_run_t *r,mp_remote_t *o,int p,const net_action_t *a) {(void)r;(void)o;(void)p;motion_calls++;motion_flags=a->flags;}
static int mp_level_remote_seat(mp_run_t *r,mp_remote_t *o,int p,const net_action_t *a) {(void)r;(void)o;(void)p;(void)a;return 0;}
static int mp_level_carry_trigger(int p,int trig) {(void)p;(void)trig;return 0;}   /* #573 #577: a Slayer fixture, nobody carries (mp_modes_stubs.h: mp_level_holds) */
static const wpn_melee_t *mp_level_carried_melee(const mp_run_t *r,int p) {(void)r;(void)p;return NULL;}
/* No sword in this fixture: a melee never starts a guest lunge. */
static void mp_level_guest_lunge_begin(mp_run_t *r, mp_remote_t *o, int p, const float eye[3],
                                       const float dir[3]) {
    (void)r; (void)o; (void)p; (void)eye; (void)dir;
}
""" + helpers + "\n".join(function(level, name) for name in (
            "mp_level_throw_begin", "mp_level_online_assets", "player_throw_begin", "player_throw_step",
            "mp_fire_human_weapon", "mp_level_remote_pickup", "mp_level_remote_weapon", "mp_level_remote_tick"))
        with tempfile.TemporaryDirectory(prefix="mp-remote-weapon-") as temp:
            directory = Path(temp)
            (directory / "mp_remote_weapon_generated.h").write_text(generated, encoding="utf-8")
            for fast in (False, True):
                exe = directory / f"remote-weapon-{int(fast)}.exe"
                flags = ["-Wno-unknown-attributes"] if clang else []  # gameplay.c's GCC-only optimize attribute
                if fast:
                    flags += ["-ffast-math"] + (["-Wno-nan-infinity-disabled"] if clang else [])
                build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-DDCE_MULTIPLAYER=1", "-Dmemalign(a,n)=malloc(n)", "-Isrc", f"-I{directory}", f"-I{sh4zam}",
                    "tests/mp_remote_weapon_test.c", "src/net/mp_net_vehicles.c", "src/gameplay.c", "src/collision.c", "src/anim.c",
                    str(sh4zam.parent / "source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS remote weapon:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")

    def test_existing_local_melee_and_match_teams(self):
        """Reuse the established local fan/team fixtures in both ELF modes."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="mp-local-melee-") as temp:
            directory = Path(temp)
            source = directory / "local_melee.c"
            source.write_text('''#define main gameplay_all_main
#include "gameplay_test.c"
#undef main
#include "ai.h"
int main(void) {
    melee_fan(); multiplayer_teams(); danger_movement_and_fire(); gameplay_release(&game);
    static ai_state_t script;
    ai_unit_t unit = {0}; script.unit = &unit; script.rows = 1;
    gameplay_actor_t actor = {0};
    actor.flags = GP_ACTOR_INVULNERABLE | GP_ACTOR_DANGER;
    ai_apply_actor(&script, 0, &actor);
    CHECK(actor.flags == GP_ACTOR_INVULNERABLE && !(actor.ai_flags & GP_AI_REMOTE_HUMAN), "rebuild clears danger, keeps invulnerability, never marks a remote human");
#if DCE_MULTIPLAYER
    actor.ai_flags = GP_AI_REMOTE_HUMAN | GP_AI_BRAINDEAD;
    actor.flags |= GP_ACTOR_DANGER;
    ai_apply_actor(&script, 0, &actor);
    CHECK(actor.ai_flags == (GP_AI_REMOTE_HUMAN | GP_AI_BRAINDEAD) && actor.flags == GP_ACTOR_INVULNERABLE, "rebuild retains remote ownership separately from danger");
#endif
    puts(failures ? "FAIL local melee/teams" : "PASS local melee/teams");
    return failures != 0;
}
''', encoding="utf-8")
            for fast in (False, True):
                for mp in (0, 1):
                    exe = directory / f"local-{int(fast)}-{mp}.exe"
                    flags = ["-Wno-unknown-attributes"] if clang else []
                    if fast:
                        flags += ["-ffast-math"] + (["-Wno-nan-infinity-disabled"] if clang else [])
                    build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-Wno-missing-field-initializers", *flags, f"-DDCE_MULTIPLAYER={mp}",
                        "-Dmemalign(a,n)=malloc(n)", "-Isrc", "-Itests", f"-I{sh4zam}", str(source),
                        "src/gameplay.c", "src/weapon.c", "src/collision.c", "src/ai.c", "src/ai_nav.c", "src/campaign.c", "-lm", "-o", str(exe)],
                        cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("PASS local melee/teams", run.stdout)
                    print(f"fast={int(fast)}, mp={mp}: {run.stdout.strip()}")
