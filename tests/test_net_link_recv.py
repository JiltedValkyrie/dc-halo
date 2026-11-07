"""PR #55 S2-6 (#69): net_link_recv steps past intercepted directory datagrams (bounded) instead of ending the frame's receive drain.

The function is cut from src/net/net_kos.c and run against a stand-in recvfrom queue. Needs host gcc."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))

HARNESS = r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef long ssize_t_;
#define ssize_t ssize_t_
typedef unsigned socklen_t;
struct in_addr { uint32_t s_addr; };
struct sockaddr_in { struct in_addr sin_addr; uint16_t sin_port; };
struct sockaddr;
enum { NET_L_DOWN, NET_L_UP };
static struct { int state, sock; } net = { NET_L_UP, 3 };
static uint32_t ntohl(uint32_t v) { return v; }
static uint16_t ntohs(uint16_t v) { return v; }
static const char *queue[128]; static unsigned qlen[128], head, tail, reads;
static void push(const char *d, unsigned n) { queue[tail] = d; qlen[tail++] = n; }
static ssize_t recvfrom(int s, void *b, unsigned cap, int f, struct sockaddr *a, socklen_t *al) {
    (void)s; (void)f; (void)al; reads++;
    if (head == tail) { errno = EAGAIN; return -1; }
    unsigned n = qlen[head] < cap ? qlen[head] : cap; memcpy(b, queue[head++], n);
    ((struct sockaddr_in *)a)->sin_addr.s_addr = 0x0a000001u; ((struct sockaddr_in *)a)->sin_port = 5150;
    return (ssize_t)n;
}
int directory_publish_intercept(const void *d, unsigned n, uint32_t ip, uint16_t port) { (void)ip; (void)port; return n == 121 && !memcmp(d, "DCEDIR1\0", 8); }
#define NET_LINK_RX_JUNK (-2)
@FUNCTION@
@PLAYLIMIT@
static int frame_drain(char *buf, unsigned cap) {   /* net_play_poll's receive loop (src/net_play.h, pinned below): game datagrams one frame takes */
    uint32_t ip; uint16_t port; unsigned junk = 0; int got = 0;
    for (unsigned i = 0; i < 8; i++) {
        int n;
        do n = net_link_recv(buf, cap, &ip, &port); while (n == NET_LINK_RX_JUNK && ++junk < NET_PLAY_JUNK_CALLS);
        if (n <= 0) break;
        got++;
    }
    return got;
}
int main(void) {
    static char junk[121] = "DCEDIR1"; static char game[40] = "DN game";
    char buf[256]; uint32_t ip; uint16_t port;
    push(junk, 121); push(game, 40);
    assert(net_link_recv(buf, sizeof buf, &ip, &port) == 40 && !memcmp(buf, "DN game", 7));   /* one junk datagram no longer ends the drain */
    assert(net_link_recv(buf, sizeof buf, &ip, &port) == 0);                                   /* then the queue is empty */
    head = tail = 0; reads = 0;
    for (int i = 0; i < 20; i++) push(junk, 121);
    push(game, 40);
    assert(net_link_recv(buf, sizeof buf, &ip, &port) == NET_LINK_RX_JUNK && reads == NET_LINK_INTERCEPT_SKIP);   /* bounded: a flood never spins one call, and says more may wait */
    head = tail = 0; reads = 0;
    for (int i = 0; i < 20; i++) push(junk, 121);
    push(game, 40);
    assert(frame_drain(buf, sizeof buf) == 1 && reads == 21 + 1);   /* #69 residual: net_play_poll's loop keeps draining: the game packet behind 20 junk comes out the same frame */
    head = tail = 0; reads = 0;
    for (int i = 0; i < 30; i++) { push(junk, 121); push(junk, 121); push(junk, 121); }
    push(game, 40);
    assert(frame_drain(buf, sizeof buf) == 0 && reads == NET_PLAY_JUNK_CALLS * NET_LINK_INTERCEPT_SKIP);   /* a 90-datagram flood: 64 reads a frame, then the frame goes on */
    assert(frame_drain(buf, sizeof buf) == 1);   /* the next frame reaches the game packet */
    net.state = NET_L_DOWN; assert(net_link_recv(buf, sizeof buf, &ip, &port) == -1);
    puts("PASS");
    return 0;
}
'''


@unittest.skipUnless(CC, "host gcc unavailable")
class LinkRecvDrain(unittest.TestCase):
    def test_intercepted_datagrams_do_not_end_the_drain(self):
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        begin = source.index("#define NET_LINK_INTERCEPT_SKIP")
        end = source.index("\n}\n", source.index("int net_link_recv(", begin)) + 3
        function = source[begin:end].replace("__attribute__((weak))", "")
        play = (ROOT / "src/net_play.h").read_text(encoding="utf-8")
        limit = next(line for line in play.splitlines() if line.startswith("#define NET_PLAY_JUNK_CALLS "))
        self.assertIn("do n = net_link_recv(p->rx, sizeof p->rx, &ip, &port); while (n == NET_LINK_RX_JUNK && ++junk < NET_PLAY_JUNK_CALLS);\n        if (n <= 0) break;", play)   # the loop frame_drain copies
        self.assertIn("#define NET_LINK_RX_JUNK (-2)", (ROOT / "src/net.h").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            c.write_text(HARNESS.replace("@FUNCTION@", function).replace("@PLAYLIMIT@", limit), encoding="utf-8")
            subprocess.run([CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-address", str(c), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("PASS", run.stdout)


if __name__ == "__main__":
    unittest.main()
