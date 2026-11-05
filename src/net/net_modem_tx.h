/* One PPP frame through the modem's 1 KB send ring, for net_kos.c's device (F-NET-MODEM). libppp sends a frame in many pieces (flag + address, protocol, each
 * data run, FCS: KOS addons/libppp/ppp.c ppp_send). On a healthy line this loops until every byte is taken, as KOS's own device does: a frame is never cut for a
 * full ring (the peer would discard it on its FCS). Only a stopped line ends the wait: no carrier, or no byte taken for stall_ms, drops the rest of this frame. A stall
 * is never final: while it lasts each later frame gets one try with no wait, and the first byte taken ends it, since a console line stopped sending for 12 s and came
 * back (11-05). Plain C with no KOS, so the host test (tests/test_net_modem_tx.py) runs it. */
#ifndef NET_MODEM_TX_H
#define NET_MODEM_TX_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t in_frame, dead, stalled;   /* the frame has begun; it was given up: its other pieces drop; no byte taken for stall_ms: frames do not wait */
    uint32_t stalls;                   /* stalls since the dial: a stall counts once however long it lasts */
} net_modem_frame_t;

typedef struct {
    int (*ready)(void *ctx);                                 /* the write would not wait (CTS: the driver's own wait has no timeout) */
    int (*write)(void *ctx, const uint8_t *data, int len);   /* bytes taken, 0 = refused */
    int (*connected)(void *ctx);
    uint32_t (*now_ms)(void *ctx);
    void (*wait)(void *ctx);
    void *ctx;
} net_modem_io_t;

/* 0 = the piece was taken whole; -1 = dropped. end_of_frame: libppp's PPP_TX_END_OF_PKT, the frame's last piece. */
static inline int net_modem_tx_piece(net_modem_frame_t *f, const net_modem_io_t *io, const uint8_t *data, size_t len, int end_of_frame, uint32_t stall_ms) {
    int rc = 0;
    size_t done = 0;
    if (!f->in_frame) { f->in_frame = 1; f->dead = 0; }
    if (f->dead) rc = -1;
    uint32_t last = rc ? 0 : io->now_ms(io->ctx);
    while (!rc && done < len) {
        const int n = io->ready(io->ctx) ? io->write(io->ctx, data + done, (int)(len - done)) : 0;
        if (n > 0) { done += (size_t)n; f->stalled = 0; last = io->now_ms(io->ctx); continue; }
        if (!io->connected(io->ctx)) { f->dead = 1; rc = -1; break; }
        if (f->stalled) { f->dead = 1; rc = -1; break; }
        if ((uint32_t)(io->now_ms(io->ctx) - last) >= stall_ms) { f->stalled = f->dead = 1; f->stalls++; rc = -1; break; }
        io->wait(io->ctx);
    }
    if (end_of_frame) f->in_frame = 0;
    return rc;
}
#endif
