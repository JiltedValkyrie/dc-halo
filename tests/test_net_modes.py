"""CTF, Oddball, King, Crazy King and Race online (F-NET-MODES): the RULES trailer, the SNAP carrier bit, the lobby's type and score rows and a whole CTF exchange across the wire. Paired runs are the gameplay proof."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C = r"""
#include "mp_net_modes.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    static mp_authority_t a, b; static mp_mode_tx_t t; static mp_mode_rx_t rx; mp_mode_state_wire_t s; uint8_t d[NET_MAX_PAYLOAD];
    memset(&s, 0, sizeof s);
    /* quiet: the two head bytes only */
    unsigned n = mp_rules_put(d, &a, 4, 10, 99);
    CHECK(mp_mode_put(d + n, &s, &t, 1, 1000) == MP_MODE_HEAD_BYTES);
    CHECK(mp_mode_rules_take(&b, &rx, 4, 99, d, n + 2, 0) && rx.valid && !rx.state.away && !rx.npending);
    CHECK(!mp_mode_rules_take(&b, &rx, 4, 98, d, n + 2, 0));                 /* another match */
    CHECK(!mp_mode_rules_take(&b, &rx, 4, 99, d, n, 0));                     /* Slayer's bytes are not this mode's */
    /* a lying flag and its position */
    s.away = 2; s.lying = 2; s.pos[1][0] = 100.5f; s.pos[1][1] = -200.25f; s.pos[1][2] = 3.0f;
    unsigned m = mp_mode_put(d + n, &s, &t, 1, 1000);
    CHECK(m == 8 && mp_mode_rules_take(&b, &rx, 4, 99, d, n + m, 0));
    CHECK(rx.state.lying == 2 && rx.state.pos[1][0] == 100.5f && rx.state.pos[1][1] == -200.25f && rx.state.pos[1][2] == 3.0f);
    CHECK(!mp_mode_rules_take(&b, &rx, 4, 99, d, n + m - 1, 0));             /* short */
    d[n + 1] = 0; CHECK(!mp_mode_rules_take(&b, &rx, 4, 99, d, n + m, 0));   /* lying but not away */
    /* events: only this guest's, once each, in order, repeats dropped, old ones gone */
    s.away = s.lying = 0;
    mp_mode_note(&t, 8, 0, 0xFF, 0, 0, 1000);
    mp_mode_note(&t, MP_MODE_NO_SOUND, 145, 1u << 1, 2, 0, 1000);
    mp_mode_note(&t, MP_MODE_NO_SOUND, 147, 1u << 2, 2, 0, 1000);
    m = mp_mode_put(d + n, &s, &t, 1, 1500);
    CHECK(m == 2 + 2 * MP_MODE_EV_BYTES && mp_mode_rules_take(&b, &rx, 4, 99, d, n + m, 0));
    CHECK(rx.npending == 2 && rx.pending[0].sound == 8 && rx.pending[1].str == 145 && rx.pending[1].a == 2);
    rx.npending = 0;
    CHECK(mp_mode_rules_take(&b, &rx, 4, 99, d, n + m, 0) && !rx.npending);  /* the repeat */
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
      CHECK(mp_mode_rules_take(&lb, &late, 4, 99, d, n + lm, 0) && late.npending == 1 && late.pending[0].seq == 200);
      CHECK(mp_mode_rules_take(&lb, &late, 4, 99, d, n + lm, 0) && late.npending == 1); }
    /* the carrier bit survives a compact entry */
    net_snap_player_t p, q; uint8_t e[NET_SNAP_COMPACT_BYTES], life;
    memset(&p, 0, sizeof p); p.flags = NET_SNAP_ALIVE; p.player = 3; p.unit_flags = NET_SNAP_CARRIER;
    net_snap_compact_put(e, &p, 7);
    CHECK(net_snap_compact_get(&q, &life, e) && (q.unit_flags & NET_SNAP_CARRIER));
    /* the types a lobby takes */
    CHECK(net_game_valid(NET_GAME_CTF, 3) && net_game_valid(NET_GAME_ODDBALL, 2) && net_game_valid(NET_GAME_SLAYER, 15));
    CHECK(!net_game_valid(NET_GAME_CTF, 2) && !net_game_valid(NET_GAME_SLAYER, 3));
    CHECK(net_game_valid(NET_GAME_KING, 2) && net_game_valid(NET_GAME_CRAZY_KING, 15) && net_game_valid(NET_GAME_RACE, 25));
    CHECK(!net_game_valid(NET_GAME_KING, 3) && !net_game_valid(NET_GAME_CRAZY_KING, 25) && !net_game_valid(NET_GAME_RACE, 2) && !net_game_valid(7, 1));
    CHECK(net_game_score_to_win(NET_GAME_KING, 2) == 3600 && net_game_score_to_win(NET_GAME_CRAZY_KING, 1) == 1800 && net_game_score_to_win(NET_GAME_RACE, 3) == 3);
    CHECK(!net_game_teams(NET_GAME_KING) && !net_game_teams(NET_GAME_CRAZY_KING) && !net_game_teams(NET_GAME_RACE));
    CHECK(net_game_teams(NET_GAME_CTF) && !net_game_teams(NET_GAME_ODDBALL));
    /* a guest's touch in vain: its console's sound, at most one per 120 ticks */
    static mp_ctf_t c; static mp_game_t g; memset(&c, 0, sizeof c); g.count = 2; g.tick = 500;
    mp_ctf_failure(&c, &g, 1); CHECK(c.fail_to == 2 && !c.nsound);
    c.fail_to = 0; g.tick = 550; mp_ctf_failure(&c, &g, 1); CHECK(!c.fail_to);
    mp_ctf_failure(&c, &g, 0); CHECK(c.nsound == 1 && c.sound[0] == MP_CTF_SND_FLAG_FAILURE && !c.fail_to);   /* the host's own, as offline */
    /* a lap time survives an event; a stale trailer length is refused */
    static mp_mode_tx_t t2; static mp_mode_rx_t rx2; static mp_authority_t a2; mp_mode_state_wire_t s2; memset(&s2, 0, sizeof s2);
    mp_mode_note(&t2, MP_MODE_NO_SOUND, MP_RACE_STR_YOU_LAP, 1u << 1, 3, 4567, 100);
    unsigned n2 = mp_rules_put(d, &a2, 4, 10, 99), m2 = mp_mode_put(d + n2, &s2, &t2, 1, 100);
    CHECK(mp_mode_rules_take(&a2, &rx2, 4, 99, d, n2 + m2, 0) && rx2.npending == 1 && rx2.pending[0].a == 3 && rx2.pending[0].b == 4567);
    /* King: hill 7 (list place 2) and who is on it, across the wire in the guest's local slots. Host slots 0, 2 on it; guest at wire slot 2. */
    static struct { mp_netgame_header_t h; mp_netgame_flag_t f[5]; } mp; memset(&mp, 0, sizeof mp); mp.h.flags = 5;
    static const int16_t ids[5] = { 0, 3, 7, 7, 7 };
    for (int i = 0; i < 5; i++) { mp.f[i].type = MP_KING_FLAG_HILL; mp.f[i].usage = ids[i]; mp.f[i].pos[0] = (float)(10 * i); mp.f[i].pos[1] = i == 3 ? 8.0f : 0.0f; }
    mp_netgame_t ng; memset(&ng, 0, sizeof ng); ng.h = &mp.h; ng.flag = mp.f;
    static mp_king_t kh, kg; mp_king_load(&kh, &ng, MP_KING_CRAZY); mp_king_load(&kg, &ng, MP_KING_CRAZY);
    CHECK(kh.hill_count == 3 && kg.hill_id == 0);
    kh.hill_id = 7; mp_king_find_hill(&kh, &ng); kh.on_hill = 1u | 1u << 2;
    memset(&s2, 0, sizeof s2); mp_mode_king_put(&s2, &kh); CHECK(s2.extra[0] == 2 && s2.extra[1] == 5);
    static mp_mode_tx_t t3; static mp_mode_rx_t rx3; n2 = mp_rules_put(d, &a2, 4, 11, 99); m2 = mp_mode_put(d + n2, &s2, &t3, 2, 200);
    CHECK(m2 == 2 + MP_MODE_KING_EXTRA && mp_mode_rules_take(&a2, &rx3, 4, 99, d, n2 + m2, MP_MODE_KING_EXTRA));
    CHECK(!mp_mode_rules_take(&a2, &rx3, 4, 99, d, n2 + m2, 0));          /* lengths are the mode's */
    mp_mode_king_take(&kg, &ng, &rx3.state, 2, 4);
    CHECK(kg.hill_id == 7 && kg.point_count == 3 && kg.hull_count == 3 && kg.hull_count == kh.hull_count && kg.center[0] == kh.center[0]);
    for (unsigned p = 0; p < 4; p++) CHECK(((kg.on_hill >> p) & 1u) == ((5u >> (unsigned)mp_snapshot_slot(2, p)) & 1u));
    rx3.state.extra[0] = 200; mp_mode_king_take(&kg, &ng, &rx3.state, 2, 4); CHECK(kg.hill_id == 7);   /* off the list: the last hill */
    /* Race: the guest rebuilds laps and flags from the score alone, and its next flag agrees with the host's, a lap's worth of touches */
    static mp_race_t rh, rg; static mp_game_t gr; memset(&gr, 0, sizeof gr); gr.count = 2; gr.v.score_to_win = 3; gr.p[0].in_game = gr.p[1].in_game = 1; gr.p[1].team = 1;
    static struct { mp_netgame_header_t h; mp_netgame_flag_t f[5]; } mr; memset(&mr, 0, sizeof mr); mr.h.flags = 5;
    for (int i = 0; i < 5; i++) { mr.f[i].type = MP_RACE_FLAG_TRACK; mr.f[i].usage = (int16_t)(i + 1); }
    ng.h = &mr.h; ng.flag = mr.f;
    CHECK(mp_race_load_rules(&rh, &ng, MP_RACE_NORMAL, MP_RACE_TEAM_MIN, NULL, NULL) == 5); rg = rh;
    static mp_game_t gg; gg = gr;
    for (int step = 0; step < 14; step++) {
        int slot = mp_race_next_slot(&rh, 1);
        CHECK(mp_race_touch(&rh, &gr, 1, slot, NULL, NULL));
        CHECK(rh.sound_to[rh.nsound - 1] == 2u);                          /* the toucher hears it, nobody else */
        mp_race_flush(&rh); gr.tick += 100; mp_race_mirror(&rh, &gr);
        for (int p = 0; p < 2; p++) gg.p[p].score = gr.p[p].score;
        mp_mode_race_take(&rg, &gg);
        CHECK(rg.laps[1] == rh.laps[1] && rg.bits[1] == rh.bits[1] && mp_race_next_slot(&rg, 1) == mp_race_next_slot(&rh, 1) && gg.team_score[1] == gr.team_score[1]);
    }
    return 0;
}
"""


class NetModes(unittest.TestCase):
    def test_codec(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        sh4 = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        if not cc:
            self.skipTest("no host compiler")
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "t.c"
            src.write_text(C)
            exe = Path(t) / "t"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-DDCE_MULTIPLAYER=1", "-I", str(ROOT / "src"), "-I", str(sh4), "-DSHZ_BACKEND=SHZ_SW", str(src), "-lm", "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout)

    def test_slayer_rules_bytes_untouched(self):
        s = (ROOT / "src/level.c").read_text(encoding="utf8", errors="surrogateescape")
        self.assertIn("if (mp_level_mode_online(r)) len += mp_level_mode_put(r, data + len, g, now);", s)
        self.assertIn("mp_level_mode_online(r) ? mp_mode_rules_take(", s)

    def test_slayer_is_the_only_type_off_the_trailer(self):
        s = (ROOT / "src/level.c").read_text(encoding="utf8", errors="surrogateescape")
        self.assertIn("return mp_mode == 2 && r->match.game.v.mode != MP_MODE_SLAYER;", s)


if __name__ == "__main__":
    unittest.main()
