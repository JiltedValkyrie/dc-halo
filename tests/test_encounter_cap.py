"""CAMPAIGN_MAX_ENCOUNTERS 64 -> 96 (disc 2 bring-up: c40 has 67 scenario encounters, c20 81), as its own change.

Pinned here:
  * the RAM it costs, as host (x86-64) sizeof: ai_state_t 57,896 -> 58,664 B (+768: 32 more ai_encounter_state_t of 24 B; live and checkpoint copies: +1,536 B), campaign_t 19,552 -> 19,680
    (+128: living[]), save_t 57,388 -> 57,396 (+8: one more blind and deaf word), campaign_snapshot_t unchanged at 17,192 (it holds no per-encounter array): about 1.7 KB on every map;
  * the save files of a10 .. b40 (map index < CAMPAIGN_DISC2_MAP) keep the 64 encounter wide blind / deaf arrays: tests/fixtures/save_v6_map0.bin and save_v6_map4.bin were written by
    the v0.3.0 savegame.c (`tests/savegame_compat_test.c write`) and today's code packs the same save to the same bytes and loads them (SAVE_VERSION 7 differs from the v0.3.0 file in the version byte only, and a version 6 file still loads); a disc 2 save (c40)
    keeps the bits of encounters 64..95 and is 8 bytes longer;
  * the compiler: a spawn row of an encounter >= 96 fails the conversion, and a disc 1 map may not ai_set_blind / ai_set_deaf an encounter >= 64 (its save would lose the bit).
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc

SIZES = r'''
#include <stdio.h>
#include "ai.h"
#include "campaign.h"
#include "savegame.h"
int main(void) {
    printf("%u %u %u %u\n", (unsigned)sizeof(ai_state_t), (unsigned)sizeof(campaign_t), (unsigned)sizeof(save_t), (unsigned)sizeof(campaign_snapshot_t));
    return 0;
}
'''


def gcc():
    return shutil.which(os.environ.get("CC", "gcc"))


class EncounterCap(unittest.TestCase):
    def test_limits(self):
        h = (ROOT / "src/campaign.h").read_text(encoding="utf-8")
        self.assertIn("#define CAMPAIGN_MAX_ENCOUNTERS 96", h)
        self.assertIn("#define CAMPAIGN_DISC1_ENCOUNTERS 64", h)
        self.assertIn("#define CAMPAIGN_DISC2_MAP 5", h)
        self.assertEqual((96, 64), (cc.MAX_ENCOUNTERS, cc.DISC1_ENCOUNTERS))
        self.assertEqual(("a10", "a30", "a50", "b30", "b40"), cc.DISC1_MAPS)

    def test_sizes(self):
        cc_ = gcc()
        if not cc_ or os.name != "nt" and sys.maxsize < 2 ** 32:
            self.skipTest("host gcc (64 bit) required")
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "sizes.c", Path(tmp) / "sizes.exe"
            src.write_text(SIZES, encoding="utf-8")
            subprocess.run([cc_, "-std=gnu17", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        # 58664, 19680, 57396, 17192 after this change (57896, 19552, 57388, 17192 with 64 encounters); the spawn tables sized at load (tests/test_spawn_tables.py) then took
        # ai_state_t's unit tables to the heap and grew the snapshot to 1216 rows: today 2624, 25616, 62436, 22232. The encounter part of each is unchanged: 32 x 24 B, 128 B, 8 B, 0.
        # + the d40 HUD timer in the snapshot (16 B; campaign_t and save_t hold one snapshot each): 2624, 25632, 62452, 22248
        # the per-difficulty squads (encounters.c:2205): CAMPAIGN_MAX_SPAWNS 1280 rows: 2624, 26480, 63172, 22968
        # CAMPAIGN_VERSION 7 (Fix B): campaign_t + the waypoint table pointer and count (host 16 B with padding, 8 B on the SH4): 26496
        # + the Jackal AI tables of J2b/J2c, per actor slot (GP_MAX_ACTORS 32): cover_last int32 x 32 = 128 B (3ec6af4) and ai_panic_t panic[32] (12 B each) + dead_seen = 388 B (f32e03a),
        # 512 B in all with the alignment: ai_state_t 3136. The campaign and save snapshots hold no ai_state_t and stay 26496 / 63172 / 22968
        # MAP_STARTS P4 (6c899ba): campaign_t + parkable[CAMPAIGN_MAX_TRACKS / 32], a bit per parkable track (192 / 32 x 4 B = 24 B, computed at load, not saved): 26520
        # unit_get_health real predicates (2026-10-29): campaign_t + player_health (a float, CAMP_P_PLAYER_HEALTH, set by the level each frame like player_shield beside it); not part
        # of the snapshot or any save (the level sets it fresh every frame, as player_grenades / player_shield do): 26528
        # F-D20-OPENING (0648b98): campaign_t + opening_in_place (1 B, host 8 with the padding), not in the snapshot: 26568
        self.assertEqual([5056, 26696, 64520, 23100], [int(x) for x in out])   # #391 R2: save_t + campaign_resume_t (1208 B: key, two 24 B bit arrays, 192 x 2 B offsets, 192 x 4 B hashes, valid; host only, a stack-free calloc), campaign_t + table_key in its padding (26696 kept); #359: + 128 B each, the begin_random run masks of the snapshot (64 sites x 2 B); F103a: the snapshot + the activating object (4 B; campaign_t 8 with its padding, save_t 4); before: ai_state_t 4672 -> 5056 (F105: ai_encounter_state_t.follow_ref 4 B x 96 encounters); campaign_t + conv_hold[] (CAMP_P_CONV_HOLD, the conversation begin / line gates, 24 B, set by the level each frame, not saved): 26528 -> 26552; save_t 63172 -> 63180 (the player allegiance records, SAVE_VERSION 8); ai_state_t 3136 -> 3520: AI_OP_FOLLOW_DISTANCE's float per encounter (96 x 4 B); -> 4672: ai_link_activation's link[3] + pvs_until per encounter (96 x 12 B, 6167076)

    def test_v030_saves_are_byte_identical_and_load(self):
        cc_ = gcc()
        if not cc_:
            self.skipTest("host gcc required")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "compat.exe"
            subprocess.run([cc_, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)",
                            "tests/savegame_compat_test.c", "src/savegame.c", "-lm", "-o", str(exe)], cwd=ROOT, check=True)
            for args in (("check", "tests/fixtures/save_v6_map0.bin", "0"), ("check", "tests/fixtures/save_v6_map4.bin", "4"), ("disc2",)):
                run = subprocess.run([str(exe), *args], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(0, run.returncode, run.stdout + run.stderr)
                self.assertIn("passed", run.stdout)

    def test_compiler_guards(self):
        src = (ROOT / "tools/assets/convert_campaign.py").read_text(encoding="utf-8")
        self.assertIn("max(k[0] for k in spawn_keys) >= MAX_ENCOUNTERS", src)
        self.assertIn("if senses and max(senses) >= DISC1_ENCOUNTERS", src)


if __name__ == "__main__":
    unittest.main()
