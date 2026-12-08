"""Match path checks: source and host only. Never gameplay proof."""
import importlib.util
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C = r'''
#include <stdio.h>
#include "mp_lobby.h"
#include "net_mock.h"
int mp_data_begin(int m) { (void)m; return 0; }
int mp_data_poll(mp_data_result_t *o) { o->build = 1; o->map_crc = 7; o->error = 0; return 1; }
void mp_data_cancel(void) {}
int main(void) {
    static mp_lobby_t l; static net_session_t s;
    s.state = NET_S_JOINED; s.proto = NET_PROTO; s.role = NET_ROLE_HOST; s.peer_nonce = 5; s.match.seed = 9;
    l.play.s = s; l.play.role = NET_ROLE_HOST; l.play.started = 1;
    if (!mp_lobby_publish_open(&l)) return 1;                 /* CHECK: lobby */
    l.host_phase = NET_PRE_READY;
    if (!mp_lobby_publish_open(&l)) return 2;
    l.host_phase = NET_PRE_LOAD;
    if (mp_lobby_publish_mode(&l) != 2) return 3;             /* LOAD: no TLS, the row's owner stays for the match */
    l.host_phase = NET_PRE_RUN;
    if (mp_lobby_publish_open(&l)) return 4;                  /* a decided match: listing ends */
    l.play.running = 1; l.play.late = 1; l.play.s.link = NET_LINK_BBA;
    if (mp_lobby_publish_mode(&l) != 1) return 7;             /* a free slot: listed */
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) l.play.peer[i].state = NET_S_JOINED;
    if (mp_lobby_publish_mode(&l) != 2) return 8;             /* full: no TLS */
    l.play.peer[0].state = NET_S_IDLE; l.play.late = 0;
    if (mp_lobby_publish_mode(&l) != 2) return 9;             /* joins off, nobody held */
    l.play.slot[0].state = NET_SLOT_HELD;
    if (mp_lobby_publish_mode(&l) != 1) return 10;            /* its owner must find the row */
    mp_lobby_games_reset(&l);                                 /* what the poll does when the session is gone */
    if (!mp_lobby_publish_open(&l)) return 5;                 /* session gone: next host may list */
    /* PING gives offset = peer ms + srtt/2 - now */
    net_session_t a; memset(&a, 0, sizeof a); a.state = NET_S_JOINED; a.role = NET_ROLE_HOST; a.srtt = 40; a.proto = NET_PROTO;
    uint8_t b[4], reply[64]; unsigned rl = 0; int kind; const uint8_t *d; unsigned dl;
    net_put32(b, 1000u);
    net_rx_dispatch(&a, NET_K_PING, b, 4, 500u, &kind, &d, &dl, reply, &rl);
    if (a.peer_clock_offset != 520 || !rl) return 6;
    /* kind counts, one row */
    static net_play_t p; memset(&p, 0, sizeof p); p.tag = 'A'; p.verbose = 1; p.s = a; p.t_row = 0;
    uint8_t pkt[20] = {0}; pkt[NET_O_KIND] = NET_K_SNAP;
    net_play_count(&p, 0, pkt, 20); net_play_count(&p, 1, pkt, 20); p.row_tx_bytes = 20;
    net_play_window(&p, 2000u);
    if (p.kind_pkts[0][NET_K_SNAP]) return 7;                 /* window resets */
    return 0;
}
'''


def load_report():
    spec = importlib.util.spec_from_file_location("session_report", ROOT / "tools/net/session_report.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class MatchSource(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")

    def test_postgame_bye_is_clean(self):
        start = self.level.index("static void mp_level_poll(void) {")
        body = self.level[start:self.level.index("\n}\n", start)]
        self.assertIn('if (!mp_run->match.game.over) /* postgame', body)

    def test_full_damage_queue_keeps_match(self):
        self.assertNotIn("damage queue unavailable", self.level)
        self.assertIn("damage_dropped++", self.level)

    def test_row_is_test_image_only_and_rate_limited(self):
        call = self.level.index("    mp_level_net_row();")
        self.assertIn("#if SERIAL_VERBOSE", self.level[call - 40:call])
        self.assertIn("now - mp_row_ms < 1000u", self.level)

    def test_poll_gap_row_is_test_image_only(self):
        menu = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        at = menu.index("poll gap %lu ms")
        self.assertGreater(at, menu.index("#if SERIAL_VERBOSE", menu.index("int mp_net_poll(")))
        self.assertLess(at, menu.index("const int status=mp_lobby_poll"))

    def test_vehicle_entry_online(self):
        start = self.level.index("static void vehicle_player_action(void) {")
        self.assertIn("if (mp_level_guest()) return;", self.level[start:start + 200])
        self.assertNotIn("vehicle_offer.object = -1;", self.level)

    def test_load_drains_publisher(self):
        self.assertIn("!mp_net_directory_drained()", self.level)
        menu = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        self.assertIn("mp_lobby_publish_open(&lobby)", menu)


ITEMS = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mp_damage.h"
int main(void) {
    uint8_t w[MP_ITEM_SYNC_BYTES]; uint32_t in[2] = {5, 0x80000000u}, out[2] = {0, 0}, newest = 0;
    mp_item_sync_put(w, 7, 9, 100, in);
    if (mp_item_sync_take(out, &newest, 8, 9, w, 20) || mp_item_sync_take(out, &newest, 7, 8, w, 20) ||
        mp_item_sync_take(out, &newest, 7, 9, w, 19)) return 1;
    if (!mp_item_sync_take(out, &newest, 7, 9, w, 20) || out[0] != 5 || out[1] != in[1] || newest != 100) return 2;
    uint32_t old[2] = {1, 1}; mp_item_sync_put(w, 7, 9, 99, old);
    if (mp_item_sync_take(out, &newest, 7, 9, w, 20) || out[0] != 5) return 3;   /* reordered older state */
    if (!mp_item_sync_due(0, 0, 0, 0) || mp_item_sync_due(1, 0, 0, 999) || !mp_item_sync_due(1, 0, 0, 1000)) return 4;
    if (mp_item_sync_due(1, 1, 0, 249) || !mp_item_sync_due(1, 1, 0, 250)) return 5;
    /* routing: only a v4 guest takes ITEMS */
    if (!net_kind_for(NET_ROLE_GUEST, NET_S_JOINED, NET_K_ITEMS) || net_kind_for(NET_ROLE_HOST, NET_S_JOINED, NET_K_ITEMS)) return 6;
    if (NET_PROTO != 8u || NET_DIRECTORY_VERSION != 4u) return 7;
    return 0;
}
'''


class Host(unittest.TestCase):
    def test_item_sync(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        with tempfile.TemporaryDirectory(prefix="net-items-") as temp:
            src = Path(temp) / "t.c"; src.write_text(ITEMS); exe = Path(temp) / "t.exe"
            subprocess.check_call([cc, "-std=c11", "-fasm", "-Wall", "-Isrc", "-Itests", "-I" + str(Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"), str(src), "-o", str(exe)], cwd=ROOT)
            self.assertEqual(subprocess.run([str(exe)]).returncode, 0)

    def test_bba_send_never_waits(self):
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        start = source.index("static int net_bba_tx(netif_t")
        shim = source[start:source.index("\n}\n", start) + 3]
        code = """#include <stdio.h>
#include <stdint.h>
typedef struct netif netif_t; struct netif {int x;};
enum {NETIF_NOBLOCK=0, NETIF_BLOCK=1};
static struct {uint32_t tx_dropped;} net; static int seen=-1, result;
static int real(netif_t *s,const uint8_t *d,int l,int b){(void)s;(void)d;(void)l;seen=b;return result;}
static int (*net_bba_tx_real)(netif_t *, const uint8_t *, int, int)=real;
""" + shim + """int main(void){netif_t n;result=0;if(net_bba_tx(&n,0,1,NETIF_BLOCK)||seen!=NETIF_NOBLOCK||net.tx_dropped)return 1;
result=-1;if(net_bba_tx(&n,0,1,NETIF_BLOCK)!=-1||net.tx_dropped!=1)return 2;return 0;}
"""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        with tempfile.TemporaryDirectory(prefix="net-bba-") as temp:
            src = Path(temp) / "t.c"; src.write_text(code); exe = Path(temp) / "t.exe"
            subprocess.check_call([cc, "-std=c11", "-fasm", str(src), "-o", str(exe)])
            self.assertEqual(subprocess.run([str(exe)]).returncode, 0)
        self.assertIn("dev->if_tx = net_bba_tx;", source)
        self.assertIn("net_bba_tx_dev->if_tx = net_bba_tx_real;", source)

    def test_publish_gate_offset_counts(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        with tempfile.TemporaryDirectory(prefix="net-match-") as temp:
            src = Path(temp) / "t.c"
            src.write_text(C)
            exe = Path(temp) / "t.exe"
            b = subprocess.run([cc, "-std=c11", "-fasm", "-DSERIAL_VERBOSE=1", "-Isrc", "-Itests", str(src), "-o", str(exe)],
                               cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(b.returncode, 0, b.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout)
            self.assertIsNotNone(re.search(r"NET A ms=2000 .* off 520 .* kt 8:1/20 kr 8:1/20", r.stdout), r.stdout)

    def test_timeline_flags_one_way_gap(self):
        rep = load_report()
        host = ("NET A join: in session with x\n"
                "NET A ms=10000 rtt=40 q=1 txB/s 2000 rxB/s 900 pkts 1 lost 0 late 0 dup 0 drop 0 off -3000 txp 9 refused 0 kt 8:10/2000 kr 7:15/900\n"
                "NET A match ms=10100 tick=30 p0=1.0,2.0,3.0,100,100 p1=4.0,5.0,6.0,50,0 score=1,0 over=0 end=0 off=-3000 fms=33 ticks=1 dpos=0.10 ddrop=0\n")
        guest = ("NET B join: in session with x\n"
                 "NET B ms=7000 rtt=40 q=1 txB/s 900 rxB/s 0 pkts 1 lost 0 late 0 dup 0 drop 0 off 3000 txp 9 refused 0 kt 7:15/900 kr\n"
                 "NET B match ms=7100 tick=28 p0=1.0,2.0,3.0,100,100 p1=4.0,5.0,9.0,50,0 score=0,0 over=0 end=0 off=3000 fms=33 ticks=1 dpos=0.10 ddrop=0\n")
        out = rep.paired_report(host.encode(), guest.encode())
        self.assertEqual(out["acceptance"], "UNQUALIFIED")
        self.assertEqual(out["timeline"]["offset_ms"], 3000)
        row = out["timeline"]["rows"][0]
        self.assertEqual(row["host_to_guest"]["flag"], "GAP")
        self.assertEqual(row["guest_to_host"]["flag"], "")
        self.assertEqual(row["disagree"]["p1_distance"], 3.0)
        self.assertFalse(row["disagree"]["score_same"])


if __name__ == "__main__":
    unittest.main()
