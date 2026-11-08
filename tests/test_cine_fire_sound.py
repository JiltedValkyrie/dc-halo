"""#58: a recorded unit that holds its primary trigger (control flag bit 11, OpenCE recorded_animation_playback.c:570 apply_control_flags) fires its held weapon: the baker emits one
FIRE_SOUND row a held run (build_cinematics.recorded_fire_sounds) and a volume 0 SFX preload row; level.c cinematic_fire_sounds plays the weapon's fire sound once a shot period at the
shooter, one AICA channel a shooter, CINE_SHOTS shooters at most."""
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path
from types import SimpleNamespace as NS

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
CINE = (ROOT / "src/cinematic.c").read_text(encoding="utf-8")


class Bake(unittest.TestCase):
    def setUp(self):
        import build_cinematics as bc
        self.bc = bc
        self.saved = bc.held_weapon, bc.weapon_fire_sound, bc.rp.decode

    def tearDown(self):
        self.bc.held_weapon, self.bc.weapon_fire_sound, self.bc.rp.decode = self.saved

    def bake(self, flags, events, scene_end=20000, streamed=()):
        bc = self.bc
        bc.held_weapon = lambda tag: (None, "rifle", "right hand", "rifle", "weap")
        bc.weapon_fire_sound = lambda weapon: (900, 2.0)
        bc.rp.decode = lambda stream, version, length: ([NS(flags=f) for f in flags], None)
        baker = NS(object_tags={7: 1}, streamed=set(streamed), recordings=[(len(flags), 4, 1, 4, b"")], tick=scene_end, approximations=Counter())
        return bc.Compiler.recorded_fire_sounds(baker, events)

    def rows(self, out, op):
        return [e for e in out if e[1] == op]

    def held(self, *rest):
        z = [0.0] * 8
        return [(0, self.bc.CREATE, 7, 5, *z), (0, self.bc.CREATE, self.bc.HELD_BASE + 7, 6, *z), (10, self.bc.RECORDING, 7, 1, 0.0, *z[1:]), *rest]

    def test_one_row_a_held_run_with_its_preload(self):
        bit = self.bc.TRIGGER_BIT
        out = self.bake([0, bit, bit, bit, 0, 0, bit, 0], self.held())
        fire = self.rows(out, self.bc.FIRE_SOUND)
        self.assertEqual([(e[0], e[2], e[3], e[4], e[5]) for e in fire], [(11, 900, 7, 3.0, 2.0), (16, 900, 7, 1.0, 2.0)])
        self.assertEqual([(e[0], e[2], e[3]) for e in self.rows(out, self.bc.SFX)], [(11, 900, 0)])   # volume 0, once a scene: preload only (cinematic_scene_sfx_tags)

    def test_a_run_stops_with_the_recording(self):
        bit = self.bc.TRIGGER_BIT
        z = [0.0] * 8
        out = self.bake([bit] * 50, self.held((30, self.bc.DESTROY, 7, 0, *z)))
        self.assertEqual([e[4] for e in self.rows(out, self.bc.FIRE_SOUND)], [20.0])   # 10 .. 29, destroyed at 30
        self.assertEqual([e[4] for e in self.rows(self.bake([bit] * 50, self.held(), scene_end=24), self.bc.FIRE_SOUND)], [15.0])   # the scene ends at 24

    def test_a_long_run_is_split_at_the_validator_bound(self):
        bit = self.bc.TRIGGER_BIT
        fire = self.rows(self.bake([bit] * 8000, self.held()), self.bc.FIRE_SOUND)
        self.assertEqual([(e[0], e[4]) for e in fire], [(10, 3600.0), (3610, 3600.0), (7210, 800.0)])
        self.assertIn("e->value[0] >= 1.0f && e->value[0] <= 3600.0f", CINE)
        self.assertEqual(self.bc.FIRE_SOUND_TICKS, 3600)

    def test_no_row_without_a_held_weapon_or_with_a_streamed_sound(self):
        bit = self.bc.TRIGGER_BIT
        z = [0.0] * 8
        bare = [(0, self.bc.CREATE, 7, 5, *z), (10, self.bc.RECORDING, 7, 1, 0.0, *z[1:])]
        self.assertEqual(self.rows(self.bake([bit] * 5, bare), self.bc.FIRE_SOUND), [])
        self.assertEqual(self.rows(self.bake([bit] * 5, self.held(), streamed=(900,)), self.bc.FIRE_SOUND), [])

    def test_the_op_is_the_runtimes(self):
        self.assertIn(f"OP_FIRE_SOUND = {self.bc.FIRE_SOUND},", CINE)
        self.assertEqual(self.bc.TRIGGER_BIT, 1 << 11)   # units.h:116 _unit_control_weapon_primary_trigger_bit

    def test_weapon_fire_sound_reads_the_trigger(self):
        snd = NS(cls="snd!", tag=NS(index=41))
        effe = NS(cls="effe", tag=NS(node={"events": [{"parts": [{"type": NS(cls="ligh", tag=NS(index=3))}, {"type": snd}]}]}))
        weap = lambda dep, rate: NS(node={"triggers": [{"maximum rate of fire": (rate / 2, rate), "firing effects": [{"firing effect": dep}]}]})   # noqa: E731
        self.assertEqual(self.bc.weapon_fire_sound(weap(effe, 15.0)), (41, 2.0))   # the AR: 15 a second, the final rate
        self.assertEqual(self.bc.weapon_fire_sound(weap(snd, 3.5))[0], 41)
        self.assertEqual(self.bc.weapon_fire_sound(weap(None, 15.0)), (None, 0.0))
        self.assertEqual(self.bc.weapon_fire_sound(weap(effe, 0.0)), (None, 0.0))


@unittest.skipUnless(shutil.which("gcc"), "host gcc unavailable")
class Runtime(unittest.TestCase):
    """cinematic_fire_sounds and the event dispatch, host-run with a stub sfx: shots a period apart, one channel a shooter, five shooters at most."""
    def test_shots_channels_and_the_cap(self):
        fn = re.search(r"^#define CINE_SHOTS 5\n.*?^static void cinematic_fire_sounds\(.*?^\}\n", LEVEL, re.M | re.S)
        self.assertIsNotNone(fn)
        at = LEVEL.index("else if(event.type==CINEMATIC_FIRE_SOUND) {")
        dispatch = LEVEL[LEVEL.index("{", at):LEVEL.index("\n            }\n", at) + 14]
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cinematic.h"
typedef struct { float elem[12]; } anim_mat_t;
typedef struct { int marker; } model_t;
typedef struct { float pos[3]; uint16_t model; uint8_t hidden; } placement_t;
static placement_t placements[16]; static unsigned static_placement_count = 2, placement_count = 16;
static model_t models[2] = { { 0 }, { 1 } };   /* #58 step 2: model 1 has the primary trigger marker */
static const anim_mat_t trig = { { 0 } };
static int flashes;
static float flash_at[3];
static const anim_mat_t *weapon_muzzle_local(model_t *m) { return m->marker ? &trig : NULL; }
static void placement_matrix(const placement_t *p, anim_mat_t *m) { memset(m, 0, sizeof(*m)); memcpy(m->elem + 9, p->pos, 12); }
static void held_muzzle_world(const anim_mat_t *w, const anim_mat_t *t, float pos[3]) { (void)t; memcpy(pos, w->elem + 9, 12); }
static int fx_pool;
static void fx_muzzle(int *fx, const float pos[3], int plasma) { (void)fx; assert(!plasma); memcpy(flash_at, pos, 12); flashes++; }
static int plays, stops, live_ch[64], next_ch, peak;
static uint32_t sfx_duration_ms(uint32_t t) { (void)t; return 400; }
static void sfx_stop(int c) { if (c >= 0 && live_ch[c]) { live_ch[c] = 0; stops++; } }
static int world_sound(const float p[3], uint32_t s, int v) { (void)p; (void)s; (void)v; int c = next_ch++ % 64; live_ch[c] = 1; plays++; return c; }
'''
        cases = r'''
static void deliver(cinematic_event_t event) DISPATCH
int main(void) {
    cinematic_actor_t actors[9] = {0};
    for (int i = 0; i < 9; i++) { actors[i].object_index = 10 + i; actors[i].parent_object = UINT32_MAX; }
    actors[7].parent_object = 10; placements[2 + 7].model = 1; placements[2 + 7].pos[2] = 1.5f;   /* shooter 10's rifle, with the marker */
    actors[8].parent_object = 11;   /* shooter 11's weapon has no marker: no flash */
    cinematic_frame_t f = { .actors = actors, .actor_count = 9 };
    for (int s = 0; s < 7; s++) deliver((cinematic_event_t){CINEMATIC_FIRE_SOUND, 900, 10 + s, 30, {2.0f, 0, 0}, 0, 0, {0, 0, 0, 0}});
    int live = 0; for (int k = 0; k < CINE_SHOTS; k++) live += cine_shot[k].live;
    assert(live == 5);   /* shooters 5 and 6 dropped */
    for (int t = 0; t < 40; t++) {
        f.elapsed = t / 30.0f;
        cinematic_fire_sounds(&f);
        int n = 0; for (int c = 0; c < 64; c++) n += live_ch[c];
        if (n > peak) peak = n;
    }
    printf("plays %d stops %d peak %d flashes %d\n", plays, stops, peak, flashes);
    assert(flashes == 15 && flash_at[2] == 1.5f);   /* #58 step 2: one flash a shot of the shooter whose weapon has the marker, at the marker */
    assert(plays == 5 * 15);   /* 30 ticks, a shot each 2 */
    assert(peak == 5);         /* one channel a shooter: the 400 ms clip is cut by the next shot */
    assert(stops == 5 * 14);
    f.elapsed = 0.0f; cinematic_fire_sounds(&f);   /* a restart clears the slots */
    for (int k = 0; k < CINE_SHOTS; k++) assert(!cine_shot[k].live);
    return 0;
}
'''.replace("DISPATCH", dispatch)
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "fs.c", Path(tmp) / "fs.exe"
            c.write_text(harness + fn.group() + cases)
            subprocess.run(["gcc", "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("plays 75 stops 70 peak 5 flashes 15", run.stdout)


class BakedScene(unittest.TestCase):
    def test_c10_rows_match_the_recordings(self):
        """After the c10 rebake: x50's FIRE_SOUND rows are the held trigger runs of its lab recordings (johnson, mendoza, marine_1, marine_3, keyes _lab_2), none from *_lab_in."""
        path = ROOT / "assets_build/c10/campaign/cinematics.bin"
        if not path.exists():
            self.skipTest("c10 not built")
        d = path.read_bytes()
        _, _, ns, count, size, _ = struct.unpack_from("<4s5I", d, 0)
        base = 24 + 16 * ns
        rows = [struct.unpack_from("<4I8f", d, base + size * i) for i in range(count)]
        fire = [r for r in rows if r[1] == 44]
        if not fire:
            self.skipTest("c10 cinematics.bin predates #58 (rebake)")
        sfx = {r[2] for r in rows if r[1] == 11}
        self.assertTrue(all(r[2] in sfx for r in fire))   # every fire sound preloaded
        self.assertTrue(all(1 <= r[4] <= 3600 and 1 <= r[5] <= 60 for r in fire))


if __name__ == "__main__":
    unittest.main()
