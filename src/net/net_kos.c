/* MULTIPLAYER network link on the Dreamcast: one UDP socket over the broadband adapter (BBA) or the modem + PPP (DreamPi), for src/net_proto.h. MP ELF only:
 * mk/mp.mk adds this object and -lppp to the MP link, the campaign build never compiles it (tests/test_net.py, tests/test_mp_makefile.py). API: src/net.h.
 *
 * What it owns: the one link (the static struct `net` below), the KOS network stack while the link is open, and for the modem the libppp interface, its
 * thread and the modem hardware. Nothing else in the game touches them. Calls come from the MULTIPLAYER HOST / JOIN page and the match loop (game thread).
 *
 * Bring-up order, and why it is not KOS_INIT_FLAGS(INIT_NET): with no Ethernet device KOS net_init returns -1 before it registers UDP or the socket layer
 * (KOS kernel/net/net_core.c:152-166), so INIT_NET at boot would leave a modem console with no sockets, and it would cost every match (also offline) the
 * stack's heap. So nothing runs until HOST / JOIN calls net_link_open(), and then (net_up_main):
 *   BBA:   bba_init once on successful detection registers the interface, then net_init(0) allocates the ring (64 KB + 3,200 B + 16 KB packet table,
 *          broadband_adapter.c:428-466). DHCP, saved BBA settings (bba_set_ispcfg during registration), or net_static_t supply the address.
 *   modem: no Ethernet device -> ppp_init (registers the "ppp" interface, libppp ppp.c:646-675), ppp_modem_init (dial, wait up to 60 s for carrier,
 *          ppp_modem.c:82-128), ppp_set_login, ppp_connect (starts the PPP thread, waits for IPCP, ppp.c:540-580), then net_init(0): it finds "ppp" with
 *          the IPCP address already set, so no DHCP.
 *   BBA:   then the gateway's MAC is waited for (net_arp_gate, one serial row "NET arp", #462).
 *   both:  socket, bind, O_NONBLOCK, then one NAT punch datagram (net_punch_nat).
 * DHCP and dialling block for seconds, so they run on a work thread; so does the close (modem_disconnect sleeps up to 7 s, modem.c:724-775). The game
 * thread only reads net_link_state() each frame, which joins a finished work thread and prints its row.
 * Sends on the modem go through our own PPP device (net_modem_dev): KOS's loops forever on a dropped line (ppp_modem.c:42 FIXME); ours loops the same way but ends
 * on a dead line (no carrier, or nothing taken for 5 s), then drops the rest of that frame (counted in the close row). The sender keeps the modem rate low (SNAP 10 Hz).
 * Open refuses (NET_E_NOMEM) with less than NET_OPEN_MIN_FREE heap free. This preflight threshold is NOT live fit acceptance: see budget risk below.
 *
 * Link lifetime (Lead + Parity ruling 2026-11-03): opened at HOST / JOIN, kept across net matches, closed when the player leaves MULTIPLAYER, starts an
 * offline (bots) match, or on an error. Dialling once per session matters: KOS ppp_shutdown does no real cleanup (ppp.c:686-715, "XXXX: Do real cleanup")
 * and never joins its thread, so each dial could leave the 32 KB thread stack behind. Here the PPP thread is found when it starts (thd_each), ended by
 * the PPP dead phase on hang-up, and joined, so its stack comes back; if it cannot be found, the leak is the known 32 KB per dial. One dial per player
 * action, never a redial loop.
 *
 * Memory (READ in KOS, the boot row NET link: up ... heap KB used measures it): nothing before HOST / JOIN. At HOST / JOIN, BBA: ring 64 KB + 3,200 B
 * + packet table 2,048 x 8 B = 83 KB (broadband_adapter.c:428-466) + the net work queue thread's stack 32 KB (workqueue.c:67-82, default THD_STACK_SIZE,
 * thread.c:414) + sockets / ARP / DHCP, small: about 116 KB. Modem: PPP thread stack 32 KB + work queue 32 KB + the modem's two 1 KB chain buffers:
 * about 67 KB. Plus the work thread's 16 KB while it runs (joined when its state is seen). All of it back at the close (the row says how much).
 * BBA registration audit 2026-11-04: old heap estimate above omitted the BBA RX worker's default 32 KB stack. Known bring-up buffers/stacks total
 * 167,040 B before allocator/thread/socket/DHCP metadata. Old resident estimate also omitted the unreferenced BBA driver. Pinned b8 relink with this
 * fix adds 8,012 B text, 4 B data, 236 B BSS; actual end-of-image growth 9,324 B including alignment. VRAM/AICA delta 0 B.
 * Measured end of load, Flycast, QA default image, host: Blood Gulch heap 7,091 KB, VRAM 701 KB; Cyclotron (the lowest) heap 6,217 KB, VRAM 1,101 KB; UPFAIL 0. Gate: heap >= 2 MB, VRAM >= 448 KB. Console owed.
 *
 * Threading: net_link_open(), net_link_state(), net_link_close() and every send / recv are game-thread calls. The work thread (bring-up, then close)
 * writes the link fields, then publishes net.state / work_done last (after a barrier); the game thread reads them first and joins it only once done.
 * Send / recv refuse unless NET_L_UP, so the socket is never shared with the close. The work thread runs one priority below the game thread (the dial
 * busy-waits, ppp_modem.c:108-110), so it gets the CPU while the game waits for the frame. The PPP thread stays level with the game and polls with thd_pass (ppp.c:396).
 * States: DOWN -> STARTING -> UP | FAILED; close from UP / FAILED: -> CLOSING -> DOWN; the game thread must keep calling net_link_state() to finish a close.
 *
 * Serial rows (game thread, once per event, never per frame): NET link up / failed / closed; NET arp (work thread, one per BBA open). Heap numbers are sys_free_ram's (level.c): the malloc arena's
 * free blocks plus the heap never taken. */
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arch/arch.h>
#include <arch/stack.h>
#include <arch/timer.h>
#include <dc/flashrom.h>
#include <dc/modem/modem.h>
#include <dc/net/broadband_adapter.h>
#include <dc/net/lan_adapter.h>
#include <dc/net/w5500_adapter.h>
#include <kos/irq.h>
#include <kos/mm.h>
#include <kos/net.h>
#include <kos/thread.h>
#include <ppp/ppp.h>
#include "../net.h"
#include "../net_proto.h"
#include "net_modem_tx.h"
#include <dc/g2bus.h>
#include "../dce_mem.h"
#include "../bbalog.h"

/* Threads: lower priority number = runs first, so +1 is one below the game thread. */
#define NET_WORK_STACK (16 * 1024)      /* the bring-up / close thread: net_init, DHCP, dial, hang-up run on it; joined when the game thread sees it done */
#define NET_WORK_PRIO (PRIO_DEFAULT + 1) /* one below the game thread: the dial's busy wait (ppp_modem.c:108-110) and the */
                                         /* frame's wait, not the frame */

/* Modem. */
#define NET_DIAL_DEFAULT "555"          /* DreamPi answers any number (KOS examples/dreamcast/modem/ppp); used when the console has no saved number */
#define NET_LOGIN_DEFAULT "dream"       /* DreamPi accepts any PAP login; used when the console has none saved (user name and password) */

/* Heap. */
#define NET_OPEN_MIN_FREE (192 * 1024)  /* known BBA buffers/stacks 167,040 B + 29,568 B provisional metadata margin; live fit still requires >=2 MB after map load */

/* NAT punch (net_punch_nat). */
#define NET_PUNCH_PORT 9                /* UDP discard: the one datagram that opens Flycast's NAT for our port */

int _ppp_enter_phase(int phase);        /* libppp internal (ppp_internal.h:97, exported): the only way to end the PPP thread's loop (ppp.c:255) */

/* The one link. Fields are written by the game thread at open and by the work thread during bring-up / close; the publish rule is in the header. */
static struct {
    volatile int state;                 /* NET_L_*; the work thread writes it last, after every field the game thread reads once it sees it */
    volatile int work_done;             /* the work thread finished (bring-up or close); the game thread joins it */
    int error, type;                    /* NET_E_* (meaningful in NET_L_FAILED), NET_LINK_* */
    volatile int trying;                /* NET_LINK_* the bring-up is on (the work thread writes it; the page says "dialling") */
    int reported;                       /* the state the last serial row was for */
    int sock;                           /* -1 = none */
    uint16_t port;                      /* local UDP port */
    net_static_t static_ip;             /* the caller's static BBA address, all 0 = DHCP */
    kthread_t *work_thd, *ppp_thd;      /* ppp_thd: libppp's thread, found after ppp_connect, joined at the close */
    tid_t tid_max;                      /* the newest thread before ppp_connect: the PPP thread is the one after */
    uint8_t net_on, ppp_on, modem_on;   /* what the close has to undo: KOS net_init done, libppp started, the modem started (hang-up) */
    uint8_t close_pending;              /* close asked while the bring-up runs: started when the bring-up is done */
    uint8_t parked;                     /* hung up for the player (state DOWN) but the stack kept: a worker was alive at the close (net_park) */
    uint32_t t_open, t_up, tx_dropped;  /* ms at open and at bring-up done; modem sends given up on (net_modem_tx) */
    size_t free_open, free_up, free_close;   /* heap free at open, at bring-up done, at close start */
} net = { .sock = -1 };

uint32_t net_link_ms(void) { return (uint32_t)timer_ms_gettime64(); }

static size_t net_free_ram(void) {   /* = sys_free_ram (level.c) */
    struct mallinfo mi = mallinfo();
    uintptr_t heap_end = (uintptr_t)mm_sbrk(0);
    size_t heap_top = _arch_mem_top - THD_KERNEL_STACK_SIZE;
    return mi.fordblks + (heap_end < heap_top ? heap_top - heap_end : 0);
}

/* IPv4 as host-order uint32 (a.b.c.d = a << 24 | ...) from KOS's 4-byte address arrays, and a UDP destination from it. */
static uint32_t net_pack_ip(const uint8_t *a) { return (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3]; }

static void net_sockaddr(struct sockaddr_in *a, uint32_t ip, uint16_t port) {
    dce_memset(a, 0, sizeof *a);
    a->sin_family = AF_INET; a->sin_port = htons(port); a->sin_addr.s_addr = htonl(ip);
}

/* ---- The modem's PPP device ---- */

#ifndef NET_MODEM_DIAG
#define NET_MODEM_DIAG 0      /* 1 = test image: counters, numbers on the failure pop-up, connect speed in the lobby status (mk/mp.mk) */
#endif
#define NET_MODEM_STALL_MS 2000u   /* no byte taken for this long: stop waiting (net_modem_tx.h). A full 1 KB ring drains in under 1 s on any line seen; only other threads wait this long; the game thread waits NET_MODEM_GAME_WAIT_MS */

/* The modem driver's send ring (KOS mdata.c: modem_write_data fills it, the modem's interrupt empties it onto the line): bytes not sent yet.
 * KOS keeps the ring under txBufferLockFlag (mdata.c: the write and the drain take it with modemDataLockFlag, a try-lock with interrupts off
 * for the set). Networking review C10 (2026-11-09): the close thread reads it under the same lock. A lock held elsewhere means the ring is
 * moving: report it pending, so the drain waits its bounded time instead of hanging up on bytes still in the ring. */
extern void *txBuffer;
extern int getChainBufferLength(void *buffer);
extern unsigned char txBufferLockFlag;
int modemDataLockFlag(unsigned char *flag);
void modemDataUnlockFlag(unsigned char *flag);
static int net_modem_tx_pending(void) {
    if (!txBuffer) return 0;
    if (!modemDataLockFlag(&txBufferLockFlag)) return 1;
    const int pending = getChainBufferLength(txBuffer);
    modemDataUnlockFlag(&txBufferLockFlag);
    return pending;
}

#if NET_MODEM_DIAG
/* The bytes both ways, seen at the modem driver (link --wrap=modem_write_data / modem_read_data): no serial port on a console. */
typedef struct { uint32_t bytes, frames, lcp[3], other; uint16_t at; uint8_t esc, head[4]; } net_diag_dir_t;
extern int __real_modem_write_data(unsigned char *data, int size);
extern int __real_modem_read_data(unsigned char *data, int size);
static struct { net_diag_dir_t tx, rx; uint32_t refused, polls; uint8_t first[6], first_n; } net_diag;
static char net_diag_row[120];

/* A frame: 7E, FF 03 (may be compressed away after LCP), protocol, code; 7D escapes. Counts LCP Request / Ack / other, and frames of any other protocol. */
static void net_diag_feed(net_diag_dir_t *d, const uint8_t *p, int n) {
    d->bytes += (uint32_t)n;
    for (int i = 0; i < n; i++) {
        uint8_t c = p[i];
        if (c == 0x7E) {
            if (d->at >= 4) d->frames++;
            d->at = 0; d->esc = 0;
            continue;
        }
        if (c == 0x7D) { d->esc = 1; continue; }
        if (d->esc) { c ^= 0x20; d->esc = 0; }
        if (d->at == 0 && c == 0xFF) { d->at = 1; continue; }     /* address */
        if (d->at == 1 && c == 0x03) { d->at = 2; continue; }     /* control */
        if (d->at < 2) d->at = 2;                                 /* compressed address + control */
        if (d->at < 5) d->head[d->at - 2] = c;
        if (d->at == 4) {                                         /* protocol two bytes, then the code */
            if (d->head[0] == 0xC0 && d->head[1] == 0x21) d->lcp[c == 1 ? 0 : c == 2 ? 1 : 2]++;
            else d->other++;
        }
        if (d->at < 1000) d->at++;
    }
}
int __wrap_modem_write_data(unsigned char *data, int size) {
    const int n = __real_modem_write_data(data, size);
    if (n > 0) net_diag_feed(&net_diag.tx, data, n);
    if (n < size) net_diag.refused++;
    return n;
}
int __wrap_modem_read_data(unsigned char *data, int size) {
    const int n = __real_modem_read_data(data, size);
    net_diag.polls++;
    if (n > 0) {
        net_diag_feed(&net_diag.rx, data, n);
        for (int i = 0; i < n && net_diag.first_n < sizeof net_diag.first; i++) net_diag.first[net_diag.first_n++] = data[i];
    }
    return n;
}
/* Numbers at the failure, before the close changes them. M: the modem's status register (mintr.c 0xF: 0x80 carrier; mdata.c 0x20 CTS). */
static void net_diag_snapshot(void) {
    const uint8_t st = g2_read_8(0xA0600400 + 0xF * 4);
    const uint8_t *f = net_diag.first;
    snprintf(net_diag_row, sizeof net_diag_row, "TX B%lu F%lu R%lu K%d L%lu/%lu/%lu RX B%lu F%lu L%lu/%lu/%lu O%lu P%lu C%lu M%u%u %02X%02X%02X%02X%02X%02X",
             (unsigned long)net_diag.tx.bytes, (unsigned long)net_diag.tx.frames, (unsigned long)net_diag.refused, txBuffer ? net_modem_tx_pending() : -1,
             (unsigned long)net_diag.tx.lcp[0], (unsigned long)net_diag.tx.lcp[1], (unsigned long)net_diag.tx.lcp[2],
             (unsigned long)net_diag.rx.bytes, (unsigned long)net_diag.rx.frames, (unsigned long)net_diag.rx.lcp[0], (unsigned long)net_diag.rx.lcp[1], (unsigned long)net_diag.rx.lcp[2],
             (unsigned long)net_diag.rx.other, (unsigned long)net_diag.polls, (unsigned long)modem_get_connection_rate(), (st >> 7) & 1u, (st >> 5) & 1u, f[0], f[1], f[2], f[3], f[4], f[5]);
    printf("NET modem: %s\n", net_diag_row);
}
const char *net_link_modem_diag(void) { return net_diag_row; }
const char *net_link_modem_row(void);
#endif

/* KOS's own (ppp_modem.c:35-48) loops until the modem takes every byte, forever on a dropped line and holding the PPP mutex. Ours loops the same way on a healthy
 * line, and a frame is never cut for a refusal (first console runs 11-05: dropping at a full ring gave 36% bad frames; the looping send gave 0 at the full rates).
 * Only a stopped line ends it, and never for good (net_modem_tx.h): no carrier, or no byte taken for NET_MODEM_STALL_MS. CTS is read before each write because modem_write_data waits on
 * CTS with no timeout, holding its lock (mdata.c). libppp ignores the result, so sendto still reports the bytes: drops show only in net.tx_dropped (the close row).
 * Set with ppp_set_device after ppp_modem_init dialled (it sets KOS's own); the rest is ppp_modem.c's, the hang-up is the close thread's (net_down_main). */
static int net_modem_detect(ppp_device_t *self) { (void)self; return modem_is_connected() ? 0 : -1; }   /* also the device's init */
static int net_modem_shutdown(ppp_device_t *self) { (void)self; return 0; }

static int net_mio_ready(void *c) { (void)c; return (g2_read_8(0xA0600400 + 0xF * 4) & 0x20) != 0; }   /* CTS (mdata.c) */
static int net_mio_write(void *c, const uint8_t *d, int n) { (void)c; return modem_write_data((unsigned char *)d, n); }
static int net_mio_connected(void *c) { (void)c; return modem_is_connected(); }
static uint32_t net_mio_now(void *c) { (void)c; return net_link_ms(); }
static void net_mio_wait(void *c) { (void)c; thd_pass(); }
static const net_modem_io_t net_modem_io = { net_mio_ready, net_mio_write, net_mio_connected, net_mio_now, net_mio_wait, NULL };
#define NET_MODEM_GAME_WAIT_MS 16u   /* the game thread's wait a frame (net_modem_tx_piece_capped) */
static kthread_t *net_game_thread;   /* set at dial: net_link_open runs on the game thread */
static net_modem_frame_t net_modem_frame;   /* under libppp's mutex: ppp_send holds it for the whole frame; cleared at each dial */

#if NET_MODEM_DIAG
static uint32_t net_diag_stalls;
static uint8_t net_diag_stall_regs[4];
#endif
static int net_modem_tx(ppp_device_t *self, const uint8_t *data, size_t len, uint32_t flags) {
    (void)self;
    const int rc = net_modem_tx_piece_capped(&net_modem_frame, &net_modem_io, data, len, (flags & PPP_TX_END_OF_PKT) != 0, NET_MODEM_STALL_MS,
                                             thd_get_current() == net_game_thread ? NET_MODEM_GAME_WAIT_MS : 0u);
    if (rc) net.tx_dropped++;
#if NET_MODEM_DIAG
    if (net_modem_frame.stalls != net_diag_stalls) {   /* the modem's own words as the stall begins (mintr.c): F status (80 carrier, 20 CTS), E (80 retrain detected, 1F speed), C CONF, A ABCODE */
        net_diag_stalls = net_modem_frame.stalls;
        net_diag_stall_regs[0] = g2_read_8(0xA0600400 + 0xF * 4);
        net_diag_stall_regs[1] = g2_read_8(0xA0600400 + 0xE * 4);
        net_diag_stall_regs[2] = g2_read_8(0xA0600400 + 0x12 * 4);
        net_diag_stall_regs[3] = g2_read_8(0xA0600400 + 0x14 * 4);
    }
#endif
    return rc;
}

static const uint8_t *net_modem_rx(ppp_device_t *self, ssize_t *out_len) {   /* = ppp_modem_rx (ppp_modem.c:50-66) */
    static uint8_t rb[1024];
    (void)self;
    const int n = modem_read_data(rb, sizeof rb);
    *out_len = n;
    return n ? rb : NULL;
}

static ppp_device_t net_modem_dev = {
    .name = "modem", .descr = "PPP over the Dreamcast modem, send ends only on a stopped line",
    .detect = net_modem_detect, .init = net_modem_detect, .shutdown = net_modem_shutdown, .tx = net_modem_tx, .rx = net_modem_rx,
};

/* ---- Bring-up (work thread) ---- */

/* Each returns NET_E_NONE or the NET_E_* that ends the bring-up. */

/* KOS ipv4 always passes NETIF_BLOCK; bba_rtx then waits with no timeout on link and
 * TX buffer (broadband_adapter.c:660-668), so a pulled cable hangs the game thread.
 * As net_modem_tx: never wait, drop and count. Installed only after DHCP. */
static int (*net_bba_tx_real)(netif_t *, const uint8_t *, int, int);
static int net_bba_tx(netif_t *self, const uint8_t *data, int len, int blocking) {
    (void)blocking;
    const int r = net_bba_tx_real(self, data, len, NETIF_NOBLOCK);
    if (r < 0) net.tx_dropped++;
    return r;
}
static netif_t *net_bba_tx_dev;
enum { NET_ETHER_BBA, NET_ETHER_LAN, NET_ETHER_W5500 };
static uint8_t net_ether_kind;   /* which Ethernet the bring-up registered; every one reports NET_LINK_BBA */

/* Register the Ethernet once: a BBA wins; with none, the Sega LAN adapter, then a W5500 (MACRAW). KOS registers each as a normal interface. */
static int net_ether_register(void) {
    static uint8_t registered, serial_probed;   /* serial_probed: no LAN adapter or W5500 answered once; not asked again this boot */
    if (registered) return 0;
    if (bba_init() >= 0) {
        registered = 1;
        return 0;
    }
    if (serial_probed) return -1;
    if (la_init() >= 0) {
        net_ether_kind = NET_ETHER_LAN;
        registered = 1;
        return 0;
    }
    if (w5500_adapter_init(NULL, true) < 0) {
        serial_probed = 1;
        return -1;
    }
    net_ether_kind = NET_ETHER_W5500;
    registered = 1;
    return 0;
}

#if defined(NET_LOG) && NET_LOG
/* bba_init appends a static interface that net_shutdown never removes: registered once,
 * by the bring-up or by the log row while the link is down (net_up_bba has the note). */
static int net_bba_register(void) {
    static uint8_t registered;
    if (!registered) {
        if (net_ether_register() < 0) return -1;
        registered = 1;
    }
    return 0;
}

/* The network log (src/bbalog.c) shares the adapter with the link. While the link is down
 * the log starts the adapter alone and its received packets are dropped; the bring-up gives
 * them back to the network stack, and the close starts the adapter again for the log. */
static net_input_func bba_log_input;    /* KOS's packet target, kept while the log drops */
static netif_t *bba_log_dev;            /* the registered adapter */
static uint8_t bba_log_alone;           /* 1: the log started the adapter, the stack is down */
static uint8_t bba_log_wanted;          /* 1: the log row is ON */

static int bba_log_drop(netif_t *dev, const uint8_t *data, int len) {
    (void)dev;
    (void)data;
    (void)len;
    return 0;
}

static netif_t *bba_log_find_bba(void) {
    netif_t *dev;
    LIST_FOREACH(dev, &net_if_list, if_list) {
        if (!strcmp(dev->name, "bba"))
            return dev;
    }
    return NULL;
}

static int bba_log_start_alone(void) {
    if (net_bba_register() < 0) return BBALOG_NO_ADAPTER;
    bba_log_dev = bba_log_find_bba();
    if (!bba_log_dev) return BBALOG_NO_ADAPTER;
    bba_log_input = net_input_set_target(bba_log_drop);
    if (bba_log_dev->if_init(bba_log_dev) < 0) {
        net_input_set_target(bba_log_input);
        return BBALOG_NO_ADAPTER;
    }
    if (bba_log_dev->if_start(bba_log_dev) < 0) {
        bba_log_dev->if_shutdown(bba_log_dev);
        net_input_set_target(bba_log_input);
        return BBALOG_NO_ADAPTER;
    }
    bba_log_alone = 1;
    return BBALOG_ON;
}

int bba_log_adapter_start(void) {
    if (net.net_on && net.type != NET_LINK_BBA) return BBALOG_BUSY;
    if (!net.net_on && (net.state == NET_L_STARTING || net.state == NET_L_CLOSING))
        return BBALOG_BUSY;
    int state = BBALOG_ON;
    if (net.net_on)
        bba_log_dev = net_default_dev;
    else
        state = bba_log_start_alone();
    bba_log_wanted = state == BBALOG_ON;
    return state;
}

/* A bring-up already running takes the adapter over itself. */
void bba_log_adapter_stop(void) {
    bba_log_wanted = 0;
    if (!bba_log_alone || net.state == NET_L_STARTING) return;
    if (bba_log_dev->flags & NETIF_RUNNING) bba_log_dev->if_stop(bba_log_dev);
    if (bba_log_dev->flags & NETIF_INITIALIZED) bba_log_dev->if_shutdown(bba_log_dev);
    net_input_set_target(bba_log_input);
    bba_log_alone = 0;
}

netif_t *bba_log_adapter(void) { return bba_log_dev; }

/* Bring-up: the network stack takes the adapter's packets from here on. */
static void bba_log_hand_over(void) {
    if (!bba_log_alone) return;
    net_input_set_target(bba_log_input);
    bba_log_alone = 0;
}

/* Close: the log keeps sending once the stack is gone. */
static void bba_log_take_back(void) {
    if (bba_log_wanted && !bba_log_alone) bba_log_start_alone();
}
#endif

static int net_up_bba(void) {
#if defined(NET_LOG) && NET_LOG
    if (net_bba_register() < 0) return NET_E_NO_ADAPTER;
    bba_log_hand_over();
#else
    /* INIT_DEFAULT omits eth_init. Register lazily before net_init scans devices.
     * KOS broadband_adapter.c:bba_init appends a static interface; net_shutdown
     * stops it but never unregisters it. Keep success across close/reopen, or a
     * second insertion corrupts the interface list. Failed detection may retry
     * on the next explicit open. Only the serialized net-up worker writes this. */
    if (net_ether_register() < 0) return NET_E_NO_ADAPTER;
#endif
    if (net_init(net.static_ip.ip) < 0) {
        /* net_init can fail AFTER device activation but BEFORE net_initted
         * (net_core.c:164-166). net_shutdown then does nothing. Keep the static
         * interface pointer and finish only cleanup its flags still require.
         * DHCP failures instead have net_initted set: normal shutdown already
         * clears those flags. A saved IP never turns failed startup into UP. */
        netif_t *failed = net_default_dev;
        net_shutdown();
        if (failed) {
            if ((failed->flags & NETIF_RUNNING) && failed->if_stop)
                failed->if_stop(failed);
            if ((failed->flags & NETIF_INITIALIZED) && failed->if_shutdown)
                failed->if_shutdown(failed);
        }
        net_set_default(NULL);
        return NET_E_STARTUP; /* detected BBA: no modem fallback */
    }
    net.net_on = 1;
    netif_t *dev = net_default_dev;
    if (!dev || !dev->ip_addr[0]) return NET_E_DHCP;
    if (net.static_ip.ip) {   /* net_init set the address when DHCP refused it; the rest is ours */
        if (net.static_ip.netmask) net_ipv4_parse_address(net.static_ip.netmask, dev->netmask);
        if (net.static_ip.gateway) net_ipv4_parse_address(net.static_ip.gateway, dev->gateway);
    }
    net.type = NET_LINK_BBA;
    net_bba_tx_real = dev->if_tx; net_bba_tx_dev = dev; dev->if_tx = net_bba_tx;
    return NET_E_NONE;
}

/* The console's saved dial-up settings (the DC's own ISP setup), or the DreamPi defaults. */
typedef struct { char number[32], login[32], pass[24]; } net_isp_t;

/* Copies a flashrom string field (not always terminated) or the fallback when empty. noinline: inlined at its 3 call sites it costs 60+ B of code. */
__attribute__((noinline)) static void net_isp_field(char *out, size_t cap, const char *field, size_t field_len, const char *fallback) {
    size_t n = strnlen(field, field_len);
    if (!n) { strncpy(out, fallback, cap - 1); out[cap - 1] = 0; return; }
    if (n > cap - 1) n = cap - 1;
    dce_memcpy(out, field, n); out[n] = 0;
}

static void net_isp_read(net_isp_t *isp) {
    flashrom_ispcfg_t cfg;
    dce_memset(&cfg, 0, sizeof cfg);
    flashrom_get_ispcfg(&cfg);   /* no saved settings: the fields stay empty, the DreamPi defaults are used */
    net_isp_field(isp->number, sizeof isp->number, cfg.phone1, sizeof cfg.phone1, NET_DIAL_DEFAULT);
    net_isp_field(isp->login, sizeof isp->login, cfg.ppp_login, sizeof cfg.ppp_login, NET_LOGIN_DEFAULT);
    net_isp_field(isp->pass, sizeof isp->pass, cfg.ppp_passwd, sizeof cfg.ppp_passwd, NET_LOGIN_DEFAULT);
}

/* Modem step 1: register the "ppp" interface and dial; leaves our bounded device in place of KOS's. net.ppp_on from here: the close must undo it. */
static int net_modem_dial(const char *number) {
    int rate = 0;   /* the connect rate, not used */
    dce_memset(&net_modem_frame, 0, sizeof net_modem_frame);
#if NET_MODEM_DIAG
    net_diag_stalls = 0; dce_memset(net_diag_stall_regs, 0, sizeof net_diag_stall_regs);
#endif
    if (ppp_init() < 0) return NET_E_PPP;
    net.ppp_on = net.modem_on = 1;   /* modem_on before ppp_modem_init: a dial that fails half-way still gets modem_shutdown */
    switch (ppp_modem_init(number, 1, &rate)) {   /* blind dial: a DreamPi gives no dial tone */
    case 0: break;
    case -1: return NET_E_NO_ADAPTER;             /* modem_init failed: no modem either */
    case -2: return NET_E_NO_DIALTONE;
    default: return NET_E_NO_CARRIER;             /* -3 dial refused, -4 no carrier in 60 s */
    }
    ppp_set_device(&net_modem_dev);
    return NET_E_NONE;
}

/* Modem step 2: PPP login and IPCP; finds the PPP thread libppp starts, so the close can end and join it: the oldest thread newer than tid_max that
 * has KOS's default label (libppp names none, thread.c:485-486; ours are labelled), then labelled "ppp". */
static int net_tid_max(kthread_t *t, void *user) { tid_t *m = user; if (t->tid > *m) *m = t->tid; return 0; }
static int net_find_ppp(kthread_t *t, void *user) {
    (void)user;
    if (t->tid > net.tid_max && t != thd_get_current() && !strcmp(thd_get_label(t), "unnamed") && (!net.ppp_thd || t->tid < net.ppp_thd->tid))
        net.ppp_thd = t;
    return 0;
}

static int net_modem_connect(const net_isp_t *isp) {
    ppp_set_login(isp->login, isp->pass);
    net.tid_max = 0;
    irq_mask_t irq = irq_disable();   /* thd_each walks the thread list unlocked (thread.c:121-131): no thread made or ended mid-walk; the callbacks only read */
    thd_each(net_tid_max, &net.tid_max);
    irq_restore(irq);
    const int connected = ppp_connect();
    irq = irq_disable();
    thd_each(net_find_ppp, NULL);   /* also after a failed connect: its thread ended on its own (LCP dead phase) and is joined at close */
    irq_restore(irq);
    if (net.ppp_thd) thd_set_label(net.ppp_thd, "ppp");
#if NET_MODEM_DIAG
    if (connected < 0) net_diag_snapshot();
#endif
    if (connected < 0) return NET_E_PPP;   /* the PPP thread stays at KOS's default, level with the game: one below it starved receive on a console (11-05) */
    return NET_E_NONE;
}

static int net_up_modem(void) {
    net_isp_t isp;
    net_isp_read(&isp);
    int err = net_modem_dial(isp.number);
    if (err) return err;
    err = net_modem_connect(&isp);
    if (err) return err;
    if (net_init(0) < 0) return NET_E_PPP;   /* finds "ppp" with its address set: no DHCP */
    net.net_on = 1;
    net.type = NET_LINK_MODEM;
    return NET_E_NONE;
}

/* Flycast's NAT (core/network/picoppp.cpp findSocket) opens the PC-side socket for a DC port only once the DC has sent from it, so a host that has not
 * sent yet never hears the first HELLO (NETPLAY_SPIKE.md 1.2). One byte to the gateway's discard port opens it; on a real LAN it is dropped. */
static void net_punch_nat(int sock) {
    netif_t *dev = net_default_dev;
    struct sockaddr_in a;
    if (!dev || !dev->gateway[0]) return;
    net_sockaddr(&a, net_pack_ip(dev->gateway), NET_PUNCH_PORT);
    sendto(sock, "", 1, 0, (struct sockaddr *)&a, sizeof a);
}

/* #462 (b21 serial, Flycast BBA 2026-11-22: link re-opened "up after 30 ms", the list's 2nd fetch failed with errno 114 = ENETUNREACH at 0 ms and on 4 connect tries over 1.77 s):
 * net_arp_lookup returns -1 for a cache entry whose MAC is still all zero (kernel/net/net_arp.c:127-131) and KOS ipv4 turns that into ENETUNREACH at once
 * (net_ipv4.c:145, :268). The ARP cache is wiped at net_shutdown (net_arp.c:375), the re-open skips DHCP (the BBA interface keeps its lease, net_core.c:209), so the first
 * send (the NAT punch, 30 ms after link-up) makes the entry and a who-has that the just-restarted adapter can lose. KOS asks again only when a lookup runs more than
 * 5 s after the entry was made (net_arp.c:101-108), so every send until then fails. Here, before the link is UP and before the punch, the gateway's MAC is waited for and the
 * who-has repeated every NET_ARP_ASK_MS (net_arp_query only sends; its reply fills the same entry). Work thread. Gives up after NET_ARP_WAIT_MS and goes on as before.
 * BBA only (the modem's PPP link has no ARP); no gateway set (a plain LAN address): nothing to wait for. */
#define NET_ARP_WAIT_MS 6000u
#define NET_ARP_ASK_MS 500u
#define NET_ARP_STEP_MS 50u
static void net_arp_gate(netif_t *dev) {
    if (!dev || !dev->gateway[0]) return;
    uint8_t mac[6];
    const uint32_t from = net_link_ms();
    uint32_t asked = from;
    for (;;) {
        const int r = net_arp_lookup(dev, dev->gateway, mac, NULL, NULL, 0);   /* 0 known; -2 asked and waiting; -1 asked, no reply yet; -3 no heap */
        const uint32_t now = net_link_ms();
        if (r == 0) { printf("NET arp: gateway ok after %lu ms\n", (unsigned long)(now - from)); return; }
        if ((uint32_t)(now - from) >= NET_ARP_WAIT_MS) { printf("NET arp: gateway no answer after %lu ms\n", (unsigned long)(now - from)); return; }
        if ((uint32_t)(now - asked) >= NET_ARP_ASK_MS) { net_arp_query(dev, dev->gateway); asked = now; }
        thd_sleep(NET_ARP_STEP_MS);
    }
}

static int net_up_socket(void) {
    struct sockaddr_in a;
    const int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) return NET_E_SOCKET;
    net_sockaddr(&a, INADDR_ANY, net.port);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || fcntl(s, F_SETFL, O_NONBLOCK) < 0) { close(s); return NET_E_BIND; }
    net.sock = s;
    net_punch_nat(s);
    return NET_E_NONE;
}

static void *net_up_main(void *arg) {
    (void)arg;
    net.trying = NET_LINK_BBA;
    int err = net_up_bba();
    if (err == NET_E_NO_ADAPTER) { net.trying = NET_LINK_MODEM; err = net_up_modem(); }   /* the BBA and the modem share one port: no BBA means try the modem */
    if (!err && net.type == NET_LINK_BBA) net_arp_gate(net_default_dev);   /* before the punch: the first send must not meet a zero ARP entry (#462) */
    if (!err) err = net_up_socket();
    net.t_up = net_link_ms();
    net.free_up = net_free_ram();
    net.error = err;
    __sync_synchronize();   /* every field above before the state the game thread reads */
    net.state = err ? NET_L_FAILED : NET_L_UP;
    net.work_done = 1;
    return NULL;
}

/* F-NET-CONNECT-FIRST (2026-11-23): MULTIPLAYER holds ONE link while the player is in its menus. The flag is read, never acted on, here: the callers that used to close
 * the link after their own action (list, setup, lobby end, route) ask net_link_close_unless_held() (net.h) and leave an UP link up; the one closer is menu_net_leave. */
static uint8_t net_hold;
void net_link_hold(int on) { net_hold = on != 0; }
int net_link_held(void) { return net_hold; }

/* ---- Close (work thread) ---- */

/* The order matters: socket first, the PPP thread before its device goes, KOS net before libppp, the modem hang-up last. Each step clears its flag, so
 * a step is never done twice. */

/* Everything but the hang-up: no sleeps, so the game thread may run it when no close thread starts (no heap for its stack) and the heap comes back. */
static void net_down_free(void) {
    if (net.sock >= 0) { close(net.sock); net.sock = -1; }
    if (net.ppp_on) _ppp_enter_phase(PPP_PHASE_DEAD);   /* ends the PPP thread's loop (ppp.c:255) before its device goes */
    if (net.ppp_thd) { thd_join(net.ppp_thd, NULL); net.ppp_thd = NULL; }
    if (net_bba_tx_dev) { net_bba_tx_dev->if_tx = net_bba_tx_real; net_bba_tx_dev = NULL; }   /* static interface: never wrap twice */
    if (net.net_on) { net_shutdown(); net.net_on = 0; }   /* BBA ring, work queue, sockets */
#if defined(NET_LOG) && NET_LOG
    bba_log_take_back();
#endif
    if (net.ppp_on) {
        /* net_shutdown never reaches the ppp interface: libppp never sets NETIF_INITIALIZED on it (net_core.c:264), so its state stays up and a later
         * open would find a stale "ppp" device. ppp_shutdown unregisters it (ppp.c:686-715). */
        ppp_shutdown();
        net.ppp_on = 0;
    }
}

/* F-XP-POSTGAME-EXIT (hardware 11-09): the last bytes asked before the close (the invite tunnel's BYE, xp_tunnel.c xp_end; the game stream's close)
 * can still sit in the modem's send ring, and modem_disconnect starts the cleardown at once (modem.c:724-775), so they never left: the server
 * logged the console's game leave, then timed its tunnel out 20 s later instead of logging "left". The close thread waits for the ring to empty
 * (1 KB is about 0.3 s at 33.6k), at most NET_MODEM_DRAIN_MS for a stopped line, then NET_MODEM_DRAIN_TAIL_MS for the modem's own FIFO. Close
 * thread only (it sleeps); a parked close (net_park) still drops the line at once. */
#define NET_MODEM_DRAIN_MS 1000u
#define NET_MODEM_DRAIN_TAIL_MS 50u
static void net_modem_drain(void) {
    if (!net.modem_on || !modem_is_connected()) return;
    const uint32_t from = net_link_ms();
    while (net_modem_tx_pending() > 0 && (uint32_t)(net_link_ms() - from) < NET_MODEM_DRAIN_MS) thd_sleep(10);
    thd_sleep(NET_MODEM_DRAIN_TAIL_MS);
}

/* The close thread: the modem's send ring out, the free above, then the hang-up (modem_disconnect sleeps up to 7 s, modem.c:724-775: never on the game thread). */
static void *net_down_main(void *arg) {
    (void)arg;
    net_modem_drain();
    net_down_free();
    if (net.modem_on) {
        if (modem_is_connected()) modem_disconnect();   /* hang up, as libppp's own device shutdown does (ppp_modem.c:25-33) */
        modem_shutdown();
        net.modem_on = 0;
    }
    __sync_synchronize();
    net.work_done = 1;
    return NULL;
}

/* ---- Work thread ---- */

static int net_work_start(void *(*fn)(void *), const char *label) {
    kthread_attr_t attr = { .create_detached = false, .stack_size = NET_WORK_STACK, .prio = NET_WORK_PRIO, .label = label };
    net.work_done = 0;
    net.work_thd = thd_create_ex(&attr, fn, NULL);
    return net.work_thd ? 0 : -1;
}

static void net_work_join(void) {   /* call once the thread has published work_done / its state: it is about to return, so this does not wait */
    if (net.work_thd) { thd_join(net.work_thd, NULL); net.work_thd = NULL; }
}

/* No thread (no heap for its stack): the fast part runs here (the heap comes back), the hang-up stays NET_L_CLOSING and net_link_state() starts its thread
 * on a later frame; the hang-up never runs on the game thread (7 s). */
static void net_close_start(void) {
    net.close_pending = 0;
    net_aux_close();   /* the lookup socket goes with the link (game thread, before the close thread owns the stack) */
    net_lan_close();   /* and the LAN beacon's */
    net.state = NET_L_CLOSING;   /* send / recv refuse from here: the socket belongs to the close thread */
    net.free_close = net_free_ram();
    if (net.sock < 0 && !net.net_on && !net.ppp_on && !net.modem_on) { net.work_done = 1; return; }   /* nothing up (open refused): done */
    if (net_work_start(net_down_main, "net-down") == 0) return;
    net_down_free();
    net.work_done = !net.modem_on;
}

/* ---- Public API (game thread). Docs: src/net.h ---- */

int net_link_open(uint16_t local_port, const net_static_t *static_ip) {
    net_game_thread = thd_get_current();
    if (net.state == NET_L_STARTING) { net.close_pending = 0; return 0; }   /* asked again during the bring-up: it goes on (a close asked meanwhile is off) */
    if (net.state != NET_L_DOWN || net.parked) return -1;   /* parked: the old stack is not freed yet (net_park) */
    dce_memset(&net.static_ip, 0, sizeof net.static_ip);
    if (static_ip) net.static_ip = *static_ip;
    net.port = local_port ? local_port : (uint16_t)NET_PORT_CLIENT;
    net.error = NET_E_NONE; net.type = net.trying = NET_LINK_NONE; net.reported = NET_L_DOWN; net.tx_dropped = 0;
    net.t_open = net_link_ms();
    net.free_open = net_free_ram();
    if (net.free_open < NET_OPEN_MIN_FREE) { net.error = NET_E_NOMEM; net.state = NET_L_FAILED; return 0; }   /* nothing started: the row says why */
    net.state = NET_L_STARTING;
    if (net_work_start(net_up_main, "net-up") < 0) { net.error = NET_E_NOMEM; net.state = NET_L_FAILED; }
    return 0;
}

static const char *const NET_LINK_NAME[] = { "none", "BBA", "modem" };   /* indexed by NET_LINK_* */

/* The close is done (the game thread saw work_done): join the thread, print the one row, back to DOWN. */
static int net_close_finish(void) {
    net_work_join();
    const long back = (long)net_free_ram() - (long)net.free_close;   /* signed: a close can also cost a little */
    printf("NET link: closed, heap %ld KB back, %lu KB free, %lu sends dropped\n", back / 1024, (unsigned long)(net_free_ram() / 1024),
           (unsigned long)net.tx_dropped);
    net.type = NET_LINK_NONE; net.error = NET_E_NONE; net.reported = NET_L_DOWN; net.close_pending = 0;
    net.state = NET_L_DOWN;
    return NET_L_DOWN;
}

/* The one serial row for a new UP or FAILED state. */
static void net_report(int st) {
    net.reported = st;
    net_work_join();   /* done (it wrote the state last): its 16 KB stack back now, not at close */
    if (st == NET_L_UP) {
        const long used_kb = ((long)net.free_open - (long)net.free_up) / 1024;
        printf("NET adapter: %s\n", net.type == NET_LINK_BBA ? (net_ether_kind == NET_ETHER_W5500 ? "W5500 (serial port)" : net_ether_kind == NET_ETHER_LAN ? "LAN adapter" : "BBA") : "modem");
        printf("NET link: up %s port %u after %lu ms%s, heap %ld KB used, %lu KB free\n", NET_LINK_NAME[net.type], (unsigned)net.port,
               (unsigned long)(net.t_up - net.t_open), net.type == NET_LINK_MODEM ? (net.ppp_thd ? ", ppp thread found" : ", ppp thread NOT found (32 KB stays)") : "",
               used_kb, (unsigned long)(net.free_up / 1024));
    } else {
        printf("NET link: failed, error %d after %lu ms\n", net.error, (unsigned long)(net_link_ms() - net.t_open));
    }
}

/* ---- Workers that use KOS sockets off the game thread (security review S2-1, 2026-11-09) ----
 * KOS frees socket state under a thread that is still inside a socket call; nothing in net_shutdown waits for one:
 *   - fs_socket_shutdown closes every fd: fs_socket_close frees its net_socket_t (kernel/fs/fs_socket.c:33-48, 155-185);
 *   - net_tcp_shutdown closes every TCP socket: one in SYN_SENT has its condvars destroyed while connect() waits on them, then is freed, and the
 *     waiter relocks the freed mutex (kernel/net/net_tcp.c:409-414 and 467-474 close, 1113-1119 the wait, 3255-3290; cond_destroy wakes it, thread/cond.c:31-36);
 *   - net_udp_close frees the udp_sock that a blocking recvfrom sleeps on (net_udp.c:589-619, the wait :345-347);
 *   - a thread between fs_get_handle and its use (poll.c:62-100, net_udp_recvfrom :317) reads freed memory if preempted there;
 *   - a worker's later close(fd) can hit a socket a reopened link got under the same fd number.
 * Our workers use non-blocking sockets and poll at most 100 ms between cancel checks, but DNS (getaddrinfo: 4 x 500 ms), TLS crypto and modem
 * sends can hold one inside a call past the DISCONNECT bound. So the stack is freed only when no worker exists: each module's own drained test
 * (its thread joined). Weak: a build without the module has no such worker. xp_route_drained also reaps (joins) a finished route and stops a live
 * one, which a closing link ends anyway. */
extern int directory_runtime_drained(void) __attribute__((weak));
extern int directory_publish_drained(void) __attribute__((weak));
extern int directory_setup_drained(void) __attribute__((weak));
extern int directory_relay_drained(void) __attribute__((weak));
extern int crossplay_provider_drained(void) __attribute__((weak));
extern int xp_route_drained(void) __attribute__((weak));
extern int directory_console_active(void) __attribute__((weak));
static int net_workers_idle(void) {
    int busy = 0;   /* every test runs (no short cut): xp_route_drained reaps */
    if (directory_runtime_drained) busy |= !directory_runtime_drained();
    if (directory_publish_drained) busy |= !directory_publish_drained();
    if (directory_setup_drained) busy |= !directory_setup_drained();
    if (directory_relay_drained) busy |= !directory_relay_drained();
    if (crossplay_provider_drained) busy |= !crossplay_provider_drained();
    if (xp_route_drained) busy |= !xp_route_drained();
    if (directory_console_active) busy |= directory_console_active() != 0;
    return !busy;
}

/* A close asked during a modem bring-up (DISCONNECT while it says Connecting): end the wait for carrier (KOS waits up to 60 s, ppp_modem.c:108-110) and the PPP
 * negotiation now, instead of when they time out. The work thread sees the carrier flag clear / the PPP phase go dead, fails its bring-up and the close then runs.
 * Game thread, every 250 ms while asked; modemDropLine is the library's own line drop (modem.c:698, no sleep), _ppp_enter_phase(DEAD) wakes ppp_connect (ppp.c:530). */
void modemDropLine(void);
static void net_abort_bringup(void) {
    static uint32_t last_ms;
    const uint32_t now = net_link_ms();
    if (now - last_ms < 250u) return;
    last_ms = now;
    if (!net.modem_on) return;
    if (modem_is_connecting()) modemDropLine();
    else if (modem_is_connected() && net.ppp_on) _ppp_enter_phase(PPP_PHASE_DEAD);
}

/* A close with a worker still alive (DISCONNECT past NET_CLOSE_WAIT_MS): hang up for the player, keep the stack. The game socket and the lookup
 * socket are the game thread's own, closed here as the close would; the modem line drops (modemDropLine, no sleep, as net_abort_bringup) so a
 * worker's sends fail and its own deadline ends it. net_link_state reads CLOSING while parked (a caller waits; networking C11), net_link_open refuses (-1)
 * and net_link_close is a no-op; net_link_state starts the normal close (CLOSING, then DOWN: net_shutdown, ppp_shutdown, hang-up) on the first call that
 * finds every worker gone. Cost while parked:
 * the stack's heap (about 116 KB BBA, 67 KB modem) until the slowest worker's own timeout. */
static void net_park(void) {
    net.close_pending = 0;
    net_aux_close();
    net_lan_close();
    if (net.sock >= 0) { close(net.sock); net.sock = -1; }
    if (net.modem_on && (modem_is_connected() || modem_is_connecting())) modemDropLine();
    net.parked = 1;
    net.state = NET_L_DOWN;
    printf("NET link: hung up, stack kept until the workers end\n");
}

/* Every close goes here: the stack is freed only with no worker alive. */
static void net_close_or_park(void) {
    if (net_workers_idle()) net_close_start();
    else net_park();
}

/* The link's state; prints its one serial row when the state is new (game thread, so the row never interleaves with the work thread). */
int net_link_state(void) {
    int st = net.state;
    if (net.parked) {   /* the stack is still up until the last worker ends: CLOSING, not DOWN (networking review C11: DOWN here sent every re-open into a -1 "network error") */
        if (net_workers_idle()) { net.parked = 0; net_close_start(); return net.state; }
        return NET_L_CLOSING;
    }
    if (st == NET_L_STARTING && net.close_pending) net_abort_bringup();
    if (st == NET_L_CLOSING) {
        if (!net.work_thd && !net.work_done) net_work_start(net_down_main, "net-down");   /* the start failed last frame: again */
        return net.work_done ? net_close_finish() : st;
    }
    if (net.close_pending && st != NET_L_STARTING) {   /* a close asked during the bring-up: its up / failed row first, then the close */
        if (st != net.reported) net_report(st);
        net_close_or_park();
        return net.parked ? NET_L_CLOSING : net.state;   /* parked: CLOSING (C11) */
    }
    if (st == NET_L_UP && net.type == NET_LINK_MODEM && !modem_is_connected()) {   /* the line dropped (DreamPi hung up, ISP idle timeout) */
        net.error = NET_E_LINK_LOST;
        net.state = NET_L_FAILED;
    }
    st = net.state;   /* one read of the state from here on */
    if (st != net.reported && (st == NET_L_UP || st == NET_L_FAILED)) net_report(st);
    return net.state;
}

#if NET_MODEM_DIAG
const char *net_link_modem_row(void) {   /* the lobby's status: connect speed and uplink drops; "" off the modem */
    static char row[40];
    if (net.state != NET_L_UP || net.type != NET_LINK_MODEM) return "";
    snprintf(row, sizeof row, "%lu BPS D%lu S%lu", (unsigned long)modem_get_connection_rate(), (unsigned long)net.tx_dropped, (unsigned long)net_modem_frame.stalls);
    return row;
}
const char *net_link_modem_stall_row(void) {   /* the lost-session pop-up: kept from the dial on, so it reads after the link has closed. Registers: the last stall's */
    static char row[48];
    const uint8_t *m = net_diag_stall_regs;
    snprintf(row, sizeof row, "D%lu S%lu M%02X E%02X C%02X A%02X", (unsigned long)net.tx_dropped, (unsigned long)net_modem_frame.stalls, m[0], m[1], m[2], m[3]);
    return row;
}
#endif
int net_link_error(void) { return net.error; }
uint32_t net_link_tx_dropped(void) { return net.tx_dropped; }
int net_link_trying(void) { return net.state == NET_L_STARTING ? net.trying : NET_LINK_NONE; }
int net_link_type(void) { return net.state == NET_L_UP ? net.type : NET_LINK_NONE; }
uint16_t net_link_port(void) { return net.port; }

/* HOST <-> JOIN with the link up: only the socket moves (non-blocking calls, fast), the line stays up: no second dial. A bind that fails ends the link
 * (FAILED, NET_E_BIND: the page says the port is in use; close, then open again). */
int net_link_set_port(uint16_t port) {
    if (net.state != NET_L_UP) return -1;
    if (port == net.port) return 0;
    if (net.sock >= 0) { close(net.sock); net.sock = -1; }
    net.port = port;
    const int err = net_up_socket();
    if (err) { net.error = err; net.state = NET_L_FAILED; return -1; }
    return 0;
}

uint32_t net_link_gateway(void) {
    netif_t *dev = net_default_dev;
    if (net.state != NET_L_UP || !dev || net.type != NET_LINK_BBA) return 0;
    return net_pack_ip(dev->gateway);
}

static int aux_sock = -1;   /* net_aux_*: the lookup socket; only the game thread touches it */

void net_aux_close(void) { if (aux_sock >= 0) { close(aux_sock); aux_sock = -1; } }

int net_aux_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) {
    struct sockaddr_in a;
    if (net.state != NET_L_UP) return -1;
    if (aux_sock < 0) {
        const int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s < 0) return -1;
        net_sockaddr(&a, INADDR_ANY, 0);
        if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || fcntl(s, F_SETFL, O_NONBLOCK) < 0) { close(s); return -1; }
        aux_sock = s;
    }
    if (net.type == NET_LINK_MODEM && !modem_is_connected()) return -1;
    net_sockaddr(&a, ip, port);
    const ssize_t n = sendto(aux_sock, buf, len, 0, (struct sockaddr *)&a, sizeof a);
    return n < 0 ? -1 : (int)n;
}

int net_aux_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    struct sockaddr_in a;
    socklen_t al = sizeof a;
    if (net.state != NET_L_UP || aux_sock < 0) return -1;
    const ssize_t n = recvfrom(aux_sock, buf, cap, 0, (struct sockaddr *)&a, &al);
    if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    *ip = ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
    return (int)n;
}

/* net_lan_*: the LOCAL (LAN) beacon socket (net.h). One socket, made by the first open / send, bound to the listen port or to any port; UDP over the BBA only (a modem line has no LAN). */
static int lan_sock = -1;
void net_lan_close(void) { if (lan_sock >= 0) { close(lan_sock); lan_sock = -1; } }
static int net_lan_make(uint16_t listen_port) {
    if (net.state != NET_L_UP || net.type != NET_LINK_BBA) return -1;
    if (lan_sock >= 0) return 0;
    struct sockaddr_in a;
    const int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) return -1;
    net_sockaddr(&a, INADDR_ANY, listen_port);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || fcntl(s, F_SETFL, O_NONBLOCK) < 0) { close(s); return -1; }
    lan_sock = s;
    return 0;
}
int net_lan_open(uint16_t listen_port) { return net_lan_make(listen_port); }
int net_lan_send(uint16_t port, const void *buf, unsigned len) {
    if (net_lan_make(0) < 0) return -1;
    struct sockaddr_in a;
    net_sockaddr(&a, 0xFFFFFFFFu, port);
    const ssize_t n = sendto(lan_sock, buf, len, 0, (struct sockaddr *)&a, sizeof a);
    return n < 0 ? -1 : (int)n;
}
int net_lan_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    struct sockaddr_in a;
    socklen_t al = sizeof a;
    if (net.state != NET_L_UP || lan_sock < 0) return -1;
    const ssize_t n = recvfrom(lan_sock, buf, cap, 0, (struct sockaddr *)&a, &al);
    if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    *ip = ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
    return (int)n;
}

int net_link_ether(void) { return net.state == NET_L_UP && net.type == NET_LINK_BBA ? net_ether_kind : 0; }
int net_link_w5500(void) { return net.state == NET_L_UP && net.type == NET_LINK_BBA && net_ether_kind == NET_ETHER_W5500; }
uint32_t net_link_ip(void) {
    netif_t *dev = net_default_dev;
    if (net.state != NET_L_UP || !dev) return 0;
    return net_pack_ip(dev->ip_addr);
}

int net_link_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) {
    struct sockaddr_in a;
    if (net.state != NET_L_UP || net.sock < 0) return -1;
    /* no carrier: refuse here (not counted); a send that starts and then loses the carrier is dropped by net_modem_tx (counted) */
    if (net.type == NET_LINK_MODEM && !modem_is_connected()) return -1;
    net_sockaddr(&a, ip, port);
    const ssize_t n = sendto(net.sock, buf, len, 0, (struct sockaddr *)&a, sizeof a);
    return n < 0 ? -1 : (int)n;
}

#define NET_LINK_INTERCEPT_SKIP 8   /* directory datagrams one call steps past (PR #55 S2-6, #69) */
int net_link_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    if (net.state != NET_L_UP || net.sock < 0) return -1;
    /* Optional MP directory proof; bounded copy only, crypto stays on worker.
     * Ordinary DCE packets and socket ownership retain the existing path. */
    extern int directory_publish_intercept(const void *,unsigned,uint32_t,uint16_t) __attribute__((weak));
    /* An intercepted datagram is not the end of the queue: 0 here ends net_play_poll's drain for the frame, so a stranger's 121 B "DCEDIR1" stream could hold the
     * game's packets back until guests drop (PR #55 S2-6, #69). Step past up to NET_LINK_INTERCEPT_SKIP of them, then NET_LINK_RX_JUNK: the call never spins, and
     * net_play_poll calls again while junk is queued (bounded a frame). */
    for (unsigned k = 0; k < NET_LINK_INTERCEPT_SKIP; k++) {
        struct sockaddr_in a;
        socklen_t al = sizeof a;
        const ssize_t n = recvfrom(net.sock, buf, cap, 0, (struct sockaddr *)&a, &al);
        if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
        *ip = ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
        if (!(directory_publish_intercept && directory_publish_intercept(buf, (unsigned)n, *ip, *port))) return (int)n;
    }
    return NET_LINK_RX_JUNK;
}

/* The PPP thread's share of the CPU since the last call, in 1/1000 (the boot check: it must not eat the game's frame time). -1 when not on the modem. */
int net_link_ppp_load(void) {
    static uint64_t last_thd, last_all;
    if (!net.ppp_thd || net.state != NET_L_UP) return -1;
    const uint64_t thd = thd_get_cpu_time(net.ppp_thd), all = thd_get_total_cpu_time();
    const uint64_t dt = thd - last_thd, da = all - last_all;
    last_thd = thd; last_all = all;
    return da ? (int)(dt * 1000u / da) : 0;
}

/* Never blocks the frame: the close runs on the work thread (state NET_L_CLOSING, then NET_L_DOWN when a later net_link_state() sees it done); asked
 * during the bring-up (a dial waits up to 60 s for carrier) it starts once the bring-up is done. */
void net_link_close(void) {
    if (net.state == NET_L_DOWN || net.state == NET_L_CLOSING) return;
    if (net.state == NET_L_STARTING) { net.close_pending = 1; return; }
    net_work_join();
    net_close_or_park();
}
