"""#4 Pelican troop sounds: the seat enter / exit clips' sounds (docs/archive/feature/VEHICLES.md "Riders' seats and weapons").

OpenCE: units/units.c unit_animation_update :10137-10158 plays an animation's sound (animations[n].sound -> the antr's sound references, at `sound frame index`) with
object_impulse_sound_new; unit_enter_seat plays the seat's enter clip (animations[7]), unit_try_and_exit_seat its exit clip (animations[8]).
* tools/assets/convert_anims.py bake_riders: the DCVS kind 1 sound trailer (ext word bit 15, count x 16) over the a30 marine and grunt graphs (needs HALO_XISO and
  assets_build/a30/tags.pak, skips without them).
* src/anim.c anim_rider_find over that blob and over a blob without the trailer, compiled on the host.
* The level.c wiring as source rules (level.c cannot be built on the host).
"""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))

import test_rider_seats as trs  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))
NONE = 0xFFFFFFFF


@unittest.skipUnless(trs.available(), "needs HALO_XISO and assets_build/a30/tags.pak")
class RiderSoundBake(unittest.TestCase):
    def setUp(self):
        self.g = trs.Graphs.get()
        self.ca = self.g["ca"]
        import halotags as ht
        self.m = ht.load_map("a30")
        self.path = {t.index: t.path for t in self.m.tags}

    def rows(self, graph):
        b = self.g[graph]
        blob, _ = self.ca.bake_riders(b["node"], b["index"], self.g["labels"])
        return blob, self.ca.read_riders(blob)

    def test_the_marine_pelican_seats_play_their_rider_sounds(self):
        _, rows = self.rows(trs.MARINE)
        lb = rows["p-riderlb"]
        self.assertEqual(self.path[lb["enter_snd"]].rsplit("\\", 1)[-1], "p_rider_lb_enter")
        self.assertEqual(self.path[lb["exit_snd"]].rsplit("\\", 1)[-1], "p_rider_lb_exit")
        self.assertEqual((lb["enter_frame"], lb["exit_frame"]), (0, 0))   # level.c plays the sound as the clip starts: every seat clip's sound frame is 0
        for label, row in rows.items():
            for key in ("enter", "exit"):
                if row[key + "_snd"] != NONE:
                    self.assertIn(row[key + "_frame"], (0,), f"{label} {key}")

    def test_a_seat_without_a_sound_is_none(self):
        _, rows = self.rows(trs.GRUNT)
        for label, row in rows.items():
            if row[("enter_snd")] == NONE:
                self.assertEqual(row["enter_frame"], 0, label)

    def test_the_trailer_layout(self):
        blob, rows = self.rows(trs.MARINE)
        self.assertEqual(struct.unpack_from("<H", blob, 10)[0], 72 | 0x8000)
        self.assertEqual(len(blob), 12 + len(rows) * (48 + 72 + self.ca.RIDER_SOUND.size))
        self.assertEqual(self.ca.RIDER_SOUND.size, 16)

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_the_c_reader_agrees(self):
        blob, rows = self.rows(trs.MARINE)
        old = struct.pack("<4sHHHH", b"DCVS", 1, 1, len(rows), 72) + blob[12:12 + len(rows) * (48 + 72)]   # the same blob without the trailer
        prog = r'''
#include <stdio.h>
#include "anim.h"
int main(int argc, char **argv) {
    static unsigned char b[8192];
    FILE *f = fopen(argv[1], "rb"); size_t n = fread(b, 1, sizeof(b), f); fclose(f);
    for (int i = 2; i < argc; i++) {
        anim_rider_t r;
        if (anim_rider_find(b, n, argv[i], &r) < 0) { printf("%s none\n", argv[i]); continue; }
        printf("%s %u %u %d %d\n", argv[i], r.enter_snd, r.exit_snd, r.enter_snd_frame, r.exit_snd_frame);
    }
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "r.c").write_text(prog)
            (Path(d) / "new.bin").write_bytes(blob)
            (Path(d) / "old.bin").write_bytes(old)
            exe = Path(d) / "r.exe"
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(Path(d) / "r.c"),
                            str(ROOT / "src/anim.c"), str(ROOT / "src/fp_weapon.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            new = subprocess.run([str(exe), str(Path(d) / "new.bin"), "P-riderLB", "W-passenger", "nothing"], capture_output=True, text=True).stdout.split("\n")
            old_out = subprocess.run([str(exe), str(Path(d) / "old.bin"), "P-riderLB"], capture_output=True, text=True).stdout.split("\n")
        for k, label in enumerate(("P-riderLB", "W-passenger")):
            r = rows[label.lower()]
            self.assertEqual(new[k], f"{label} {r['enter_snd']} {r['exit_snd']} {r['enter_frame']} {r['exit_frame']}")
        self.assertEqual(new[2], "nothing none")
        self.assertEqual(old_out[0], f"P-riderLB {NONE} {NONE} 0 0")   # a blob without the trailer reads as no sound


class LevelWiring(unittest.TestCase):
    def test_actor_riders_play_the_clip_sounds(self):
        self.assertIn("row->enter_snd = r.enter_snd; row->exit_snd = r.exit_snd;", trs.function("vehicle_rider_rows_setup"))
        self.assertIn("world_sound(a->pos, r->exit_snd, 200);", trs.function("rider_exit_clip"))
        self.assertIn("world_sound(a->pos, r->enter_snd, 200);", trs.function("rider_enter_start"))

    def test_the_player_seat_plays_the_clip_sounds(self):
        self.assertIn("d->enter_snd = enter_snd; d->exit_snd = exit_snd;", trs.function("vehicle_seats_setup"))
        self.assertIn(".enter_snd, 200);", trs.function("vehicle_player_enter"))
        self.assertIn(".exit_snd,", trs.function("vehicle_player_request_exit"))
        self.assertIn("anim_rider_t", (ROOT / "src/anim.h").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
