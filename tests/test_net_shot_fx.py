"""Other players' shot effects: wire counters and source pins. Not gameplay proof; effects are cosmetic (F-NET-SHOT-FX)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C = r"""
#include "mp_net_vehicles.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    uint8_t e = 0;
    for (int i = 0; i < 17; i++) e = net_snap_ev_add(e, NET_SNAP_EV_SHOT);
    CHECK((e & 15) == 1 && !(e >> 4));     /* wraps within its own bits */
    for (int i = 0; i < 5; i++) e = net_snap_ev_add(e, NET_SNAP_EV_MELEE);
    CHECK((e & 15) == 1 && ((e >> 4) & 3) == 1 && !(e >> 6));
    for (int i = 0; i < 6; i++) e = net_snap_ev_add(e, NET_SNAP_EV_THROW);
    CHECK((e & 15) == 1 && ((e >> 4) & 3) == 1 && (e >> 6) == 2);
    net_snap_player_t p, q; uint8_t b[NET_SNAP_COMPACT_BYTES], life;
    memset(&p, 0, sizeof p); p.flags = NET_SNAP_ALIVE; p.player = 3; p.events = 0xA5; p.kind = 1;
    net_snap_compact_put(b, &p, 7);
    CHECK(net_snap_compact_get(&q, &life, b) && q.events == 0xA5);
    uint8_t d[MP_BLAST_BYTES]; float pos[3] = { 100.5f, -200.25f, 3.0f }, out[3], r;
    CHECK(mp_blast_put(d, 99, pos, 2.5f) == 11 && mp_blast_take(d, 11, 99, out, &r));
    CHECK(out[0] == 100.5f && out[1] == -200.25f && out[2] == 3.0f && r == 2.5f);
    CHECK(!mp_blast_take(d, 11, 98, out, &r) && !mp_blast_take(d, 10, 99, out, &r));   /* another match, a short one */
    CHECK(MP_AUTH_SNAP_BYTES(8) + MP_NV_BYTES <= NET_MAX_PAYLOAD);
    return 0;
}
"""


class ShotFx(unittest.TestCase):
    def test_codec(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        sh4 = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="shot-fx-") as t:
            src = Path(t) / "t.c"
            src.write_text(C)
            subprocess.run([cc, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-missing-field-initializers",
                            "-Isrc", f"-I{sh4}", str(src), "-lm", "-o", str(Path(t) / "t")], cwd=ROOT, check=True)
            subprocess.run([str(Path(t) / "t")], check=True, timeout=30)

    def test_host_send_lets_blast_through(self):
        net = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        body = net[net.index("unsigned mp_net_send("):]
        body = body[:body.index("\n}")]
        self.assertIn("kind == NET_K_BLAST", body)   # the send gate refused it: guests saw no blast
        proto = (ROOT / "src/net_proto.h").read_text(encoding="utf-8")
        self.assertIn("case NET_K_RULES: case NET_K_BLAST:", proto)   # the receive switch dropped it

    def test_guest_shows_only(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = level[level.index("static void mp_fx_guest("):]
        body = body[:body.index("\n}\n")]
        for banned in ("gameplay_hitscan", "gameplay_fire_projectile", "gameplay_damage", "mp_net_send"):
            self.assertNotIn(banned, body)  # cosmetic: never the game state
        self.assertIn("if (shots > 2u) shots = 2u", body)


if __name__ == "__main__":
    unittest.main()
