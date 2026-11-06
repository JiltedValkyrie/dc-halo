"""CTF and Oddball online (F-NET-MODES): the RULES trailer, the SNAP carrier bit, the lobby's type and score rows and a whole CTF exchange across the wire. Paired runs are the gameplay proof."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C = r"""
#include "mp_net_modes.h"
#include "mp_ctf.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    static mp_authority_t a, b; static mp_mode_tx_t t; static mp_mode_rx_t rx; mp_mode_state_wire_t s; uint8_t d[NET_MAX_PAYLOAD];
    memset(&s, 0, sizeof s);
    /* quiet: the two head bytes only */
    unsigned n = mp_rules_put(d, &a, 4, 10, 99);
    CHECK(mp_mode_put(d + n, &s, &t, 1, 1000) == MP_MODE_HEAD_BYTES);
    CHECK(mp_mode_rules_take(&b, &rx, 4, 99, d, n + 2) && rx.valid && !rx.state.away && !rx.npending);
    CHECK(!mp_mode_rules_take(&b, &rx, 4, 98, d, n + 2));                 /* another match */
    CHECK(!mp_mode_rules_take(&b, &rx, 4, 99, d, n));                     /* Slayer's bytes are not this mode's */
    /* a lying flag and its position */
    s.away = 2; s.lying = 2; s.pos[1][0] = 100.5f; s.pos[1][1] = -200.25f; s.pos[1][2] = 3.0f;
    unsigned m = mp_mode_put(d + n, &s, &t, 1, 1000);
    CHECK(m == 8 && mp_mode_rules_take(&b, &rx, 4, 99, d, n + m));
    CHECK(rx.state.lying == 2 && rx.state.pos[1][0] == 100.5f && rx.state.pos[1][1] == -200.25f && rx.state.pos[1][2] == 3.0f);
    CHECK(!mp_mode_rules_take(&b, &rx, 4, 99, d, n + m - 1));             /* short */
    d[n + 1] = 0; CHECK(!mp_mode_rules_take(&b, &rx, 4, 99, d, n + m));   /* lying but not away */
    /* events: only this guest's, once each, in order, repeats dropped, old ones gone */
    s.away = s.lying = 0;
    mp_mode_note(&t, 8, 0, 0xFF, 0, 0, 1000);
    mp_mode_note(&t, MP_MODE_NO_SOUND, 145, 1u << 1, 2, 0, 1000);
    mp_mode_note(&t, MP_MODE_NO_SOUND, 147, 1u << 2, 2, 0, 1000);
    m = mp_mode_put(d + n, &s, &t, 1, 1500);
    CHECK(m == 2 + 2 * MP_MODE_EV_BYTES && mp_mode_rules_take(&b, &rx, 4, 99, d, n + m));
    CHECK(rx.npending == 2 && rx.pending[0].sound == 8 && rx.pending[1].str == 145 && rx.pending[1].a == 2);
    rx.npending = 0;
    CHECK(mp_mode_rules_take(&b, &rx, 4, 99, d, n + m) && !rx.npending);  /* the repeat */
    CHECK(mp_mode_put(d + n, &s, &t, 1, 4001) == 2);                       /* past 3 s */
    /* more than the ring: the newest stay, the sequence wraps */
    for (unsigned i = 0; i < 300; i++) mp_mode_note(&t, 1, 0, 0xFF, 0, 0, 5000);
    CHECK(t.count == MP_MODE_EV_RING);
    m = mp_mode_put(d + n, &s, &t, 1, 5000);
    CHECK(m == 2 + MP_MODE_EV_WIRE * MP_MODE_EV_BYTES);
    CHECK((uint8_t)d[n + 2 + (MP_MODE_EV_WIRE - 1) * MP_MODE_EV_BYTES] == t.seq);
    /* a late joiner meets the host past sequence 128: it still plays the first event it sees, once */
    { mp_mode_rx_t late; memset(&late, 0, sizeof late); mp_authority_t lb; memset(&lb, 0, sizeof lb);
      mp_mode_tx_t lt; memset(&lt, 0, sizeof lt); lt.seq = 199;
      mp_mode_note(&lt, 8, 0, 0xFF, 0, 0, 7000);
      unsigned lm = mp_mode_put(d + n, &s, &lt, 1, 7000);
      CHECK(mp_mode_rules_take(&lb, &late, 4, 99, d, n + lm) && late.npending == 1 && late.pending[0].seq == 200);
      CHECK(mp_mode_rules_take(&lb, &late, 4, 99, d, n + lm) && late.npending == 1); }
    /* the carrier bit survives a compact entry */
    net_snap_player_t p, q; uint8_t e[NET_SNAP_COMPACT_BYTES], life;
    memset(&p, 0, sizeof p); p.flags = NET_SNAP_ALIVE; p.player = 3; p.unit_flags = NET_SNAP_CARRIER;
    net_snap_compact_put(e, &p, 7);
    CHECK(net_snap_compact_get(&q, &life, e) && (q.unit_flags & NET_SNAP_CARRIER));
    /* the types a lobby takes */
    CHECK(net_game_valid(NET_GAME_CTF, 3) && net_game_valid(NET_GAME_ODDBALL, 2) && net_game_valid(NET_GAME_SLAYER, 15));
    CHECK(!net_game_valid(NET_GAME_CTF, 2) && !net_game_valid(NET_GAME_SLAYER, 3));
    CHECK(!net_game_valid(3, 2) && !net_game_valid(4, 2) && !net_game_valid(6, 3));    /* King, Crazy King, Race */
    CHECK(net_game_teams(NET_GAME_CTF) && !net_game_teams(NET_GAME_ODDBALL));
    /* a guest's touch in vain: its console's sound, at most one per 120 ticks */
    static mp_ctf_t c; static mp_game_t g; memset(&c, 0, sizeof c); g.count = 2; g.tick = 500;
    mp_ctf_failure(&c, &g, 1); CHECK(c.fail_to == 2 && !c.nsound);
    c.fail_to = 0; g.tick = 550; mp_ctf_failure(&c, &g, 1); CHECK(!c.fail_to);
    mp_ctf_failure(&c, &g, 0); CHECK(c.nsound == 1 && c.sound[0] == MP_CTF_SND_FLAG_FAILURE && !c.fail_to);   /* the host's own, as offline */
    return 0;
}
"""


class NetModes(unittest.TestCase):
    def test_codec(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        sh4 = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"
        if not cc:
            self.skipTest("no host compiler")
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "t.c"
            src.write_text(C)
            exe = Path(t) / "t"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-I", str(sh4), "-DSHZ_BACKEND=SHZ_SW", str(src), "-lm", "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout)

    def test_slayer_rules_bytes_untouched(self):
        s = (ROOT / "src/level.c").read_text(encoding="utf8", errors="surrogateescape")
        self.assertIn("if (mp_level_mode_online(r)) len += mp_level_mode_put(r, data + len, g, now);", s)
        self.assertIn("mp_level_mode_online(r) ? mp_mode_rules_take(", s)

    def test_king_and_race_still_refused(self):
        s = (ROOT / "src/level.c").read_text(encoding="utf8", errors="surrogateescape")
        self.assertIn("r->match.game.v.mode == MP_MODE_CTF || r->match.game.v.mode == MP_MODE_ODDBALL", s)


if __name__ == "__main__":
    unittest.main()
