/* DCESTREAM row of the invite tunnel (xp_stream_diag, issue #240 C2-1): built with NET_MODEM_DIAG=1 by tests/test_nw_stream_diag.py. The row
 * is at most XP_STREAM_DIAG_MAX (160) bytes with its terminator, and short caps are never overrun. Prints "STREAM DIAG OK". */
#include <stdio.h>
#include <string.h>
#include "xp_tunnel.h"
#include "ikcp.h"

static uint32_t clock_ms(void *ctx) { (void)ctx; return 5000u; }

int main(void) {
    xp_io_t io; xp_tunnel_t t; struct IKCPCB kcp; char row[420]; size_t n; unsigned failures = 0, checks = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; printf("FAIL line %u: %s\n", (unsigned)__LINE__, #expr); } } while (0)
    memset(&io, 0, sizeof io); io.now_ms = clock_ms;
    memset(&t, 0, sizeof t); t.io = &io; t.state = XP_CONNECTED; t.heard = 0;
    memset(&kcp, 0, sizeof kcp); kcp.rmt_wnd = 128; kcp.rx_rto = 200; kcp.snd_nxt = 1234; kcp.snd_una = 1230; kcp.nsnd_que = 3;
    kcp.nsnd_buf = 2; kcp.rcv_nxt = 77; kcp.nrcv_que = 1; t.kcp = &kcp;
    t.stat_kcp_in = 4321; t.stat_kcp_bad = 2; t.stat_flow_break = 1; t.stream_used = 96;

    memset(row, 'x', sizeof row);
    n = xp_stream_diag(&t, row, sizeof row);
    CHECK(n > 40 && n <= 160);
    CHECK(row[n] == 0 && strlen(row) == n);
    CHECK(strncmp(row, "tun st=2 kcp=", 13) == 0);
    CHECK(strstr(row, "heard=5000") != NULL && strstr(row, "kin=4321") != NULL && strstr(row, "snd=1230/1234") != NULL);
    printf("row %u B: %s\n", (unsigned)n, row);

    /* a cap smaller than the row: cut and terminated, never past cap */
    memset(row, 'x', sizeof row);
    n = xp_stream_diag(&t, row, 12);
    CHECK(n == 11 && row[11] == 0 && row[12] == 'x');

    /* no KCP yet: the short form */
    t.kcp = NULL;
    n = xp_stream_diag(&t, row, sizeof row);
    CHECK(n > 0 && n < 60 && strstr(row, "no kcp") != NULL);

    CHECK(xp_stream_diag(&t, NULL, 10) == 0);
    CHECK(xp_stream_diag(&t, row, 0) == 0);

    printf("stream diag: %u failures / %u checks\n", failures, checks);
    if (!failures) printf("STREAM DIAG OK\n");
    return failures ? 1 : 0;
}
