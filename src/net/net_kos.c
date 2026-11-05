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
 *   both:  socket, bind, O_NONBLOCK, then one NAT punch datagram (net_punch_nat).
 * DHCP and dialling block for seconds, so they run on a work thread; so does the close (modem_disconnect sleeps up to 7 s, modem.c:724-775). The game
 * thread only reads net_link_state() each frame, which joins a finished work thread and prints its row.
 * Sends on the modem go through our own PPP device (net_modem_dev): KOS's loops forever on a dropped line (ppp_modem.c:42 FIXME); ours never waits: what
 * fits in the modem's ring goes, a packet that does not fit is dropped at once (counted in the close row). The sender keeps the modem rate low (SNAP 10 Hz).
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
 * fix adds 8,012 B text, 4 B data, 236 B BSS; actual end-of-image growth 9,324 B including alignment. No offset or live fit established.
 * User authorized implementation with budget risk raised in final PR. Prove end-load >=2 MB free without reducing gameplay reserves. VRAM/AICA delta 0 B.
 *
 * Threading: net_link_open(), net_link_state(), net_link_close() and every send / recv are game-thread calls. The work thread (bring-up, then close)
 * writes the link fields, then publishes net.state / work_done last (after a barrier); the game thread reads them first and joins it only once done.
 * Send / recv refuse unless NET_L_UP, so the socket is never shared with the close. The work and PPP threads run one priority below the game thread
 * (the dial busy-waits, ppp_modem.c:108-110; PPP busy-polls with thd_pass, ppp.c:396), so they get the CPU while the game waits for the frame.
 * States: DOWN -> STARTING -> UP | FAILED; close from UP / FAILED: -> CLOSING -> DOWN; the game thread must keep calling net_link_state() to finish a close.
 *
 * Serial rows (game thread, once per event, never per frame): NET link up / failed / closed. Heap numbers are sys_free_ram's (level.c): the malloc arena's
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
#include <kos/irq.h>
#include <kos/mm.h>
#include <kos/net.h>
#include <kos/thread.h>
#include <ppp/ppp.h>
#include "../net.h"
#include "../net_proto.h"

/* Threads: lower priority number = runs first, so +1 is one below the game thread. */
#define NET_WORK_STACK (16 * 1024)      /* the bring-up / close thread: net_init, DHCP, dial, hang-up run on it; joined when the game thread sees it done */
#define NET_WORK_PRIO (PRIO_DEFAULT + 1) /* one below the game thread: the dial's busy wait (ppp_modem.c:108-110) and the */
#define NET_PPP_PRIO (PRIO_DEFAULT + 1)  /* PPP thread's busy poll (ppp.c:396) take the frame's wait, not the frame */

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
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET; a->sin_port = htons(port); a->sin_addr.s_addr = htonl(ip);
}

/* ---- The modem's PPP device ---- */

/* KOS's own (ppp_modem.c:35-48) loops until the modem takes every byte, forever on a dropped line and holding the PPP mutex. A send runs on the game
 * thread (sendto), so this one writes once and never waits: what fits in the 1 KB ring (mdata.c:271-296) goes, the rest of the packet is dropped (PPP's
 * FCS makes the peer discard a cut frame). libppp ignores the result (ppp.c:126-202, ppp_send returns 0), so sendto still reports the bytes: drops show only
 * in net.tx_dropped (net_link_tx_dropped, the close row). Set with ppp_set_device after ppp_modem_init
 * dialled (it sets KOS's own); the rest is ppp_modem.c's, the hang-up is the close thread's (net_down_main). */
static int net_modem_detect(ppp_device_t *self) { (void)self; return modem_is_connected() ? 0 : -1; }   /* also the device's init */
static int net_modem_shutdown(ppp_device_t *self) { (void)self; return 0; }

static int net_modem_tx(ppp_device_t *self, const uint8_t *data, size_t len, uint32_t flags) {
    (void)self; (void)flags;
    if (modem_write_data((unsigned char *)data, (int)len) == (int)len) return 0;   /* 0 also on no carrier, or the ring busy */
    net.tx_dropped++;
    return -1;
}

static const uint8_t *net_modem_rx(ppp_device_t *self, ssize_t *out_len) {   /* = ppp_modem_rx (ppp_modem.c:50-66) */
    static uint8_t rb[1024];
    (void)self;
    const int n = modem_read_data(rb, sizeof rb);
    *out_len = n;
    return n ? rb : NULL;
}

static ppp_device_t net_modem_dev = {
    .name = "modem", .descr = "PPP over the Dreamcast modem, send never waits",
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

static int net_up_bba(void) {
    /* INIT_DEFAULT omits eth_init. Register lazily before net_init scans devices.
     * KOS broadband_adapter.c:bba_init appends a static interface; net_shutdown
     * stops it but never unregisters it. Keep success across close/reopen, or a
     * second insertion corrupts the interface list. Failed detection may retry
     * on the next explicit open. Only the serialized net-up worker writes this. */
    static uint8_t registered;
    if (!registered) {
        if (bba_init() < 0) return NET_E_NO_ADAPTER;
        registered = 1;
    }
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
    memcpy(out, field, n); out[n] = 0;
}

static void net_isp_read(net_isp_t *isp) {
    flashrom_ispcfg_t cfg;
    memset(&cfg, 0, sizeof cfg);
    flashrom_get_ispcfg(&cfg);   /* no saved settings: the fields stay empty, the DreamPi defaults are used */
    net_isp_field(isp->number, sizeof isp->number, cfg.phone1, sizeof cfg.phone1, NET_DIAL_DEFAULT);
    net_isp_field(isp->login, sizeof isp->login, cfg.ppp_login, sizeof cfg.ppp_login, NET_LOGIN_DEFAULT);
    net_isp_field(isp->pass, sizeof isp->pass, cfg.ppp_passwd, sizeof cfg.ppp_passwd, NET_LOGIN_DEFAULT);
}

/* Modem step 1: register the "ppp" interface and dial; leaves our bounded device in place of KOS's. net.ppp_on from here: the close must undo it. */
static int net_modem_dial(const char *number) {
    int rate = 0;   /* the connect rate, not used */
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
    if (connected < 0) return NET_E_PPP;
    if (net.ppp_thd) thd_set_prio(net.ppp_thd, NET_PPP_PRIO);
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
    if (!err) err = net_up_socket();
    net.t_up = net_link_ms();
    net.free_up = net_free_ram();
    net.error = err;
    __sync_synchronize();   /* every field above before the state the game thread reads */
    net.state = err ? NET_L_FAILED : NET_L_UP;
    net.work_done = 1;
    return NULL;
}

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
    if (net.ppp_on) {
        /* net_shutdown never reaches the ppp interface: libppp never sets NETIF_INITIALIZED on it (net_core.c:264), so its state stays up and a later
         * open would find a stale "ppp" device. ppp_shutdown unregisters it (ppp.c:686-715). */
        ppp_shutdown();
        net.ppp_on = 0;
    }
}

/* The close thread: the free above, then the hang-up (modem_disconnect sleeps up to 7 s, modem.c:724-775: never on the game thread). */
static void *net_down_main(void *arg) {
    (void)arg;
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
    net.state = NET_L_CLOSING;   /* send / recv refuse from here: the socket belongs to the close thread */
    net.free_close = net_free_ram();
    if (net.sock < 0 && !net.net_on && !net.ppp_on && !net.modem_on) { net.work_done = 1; return; }   /* nothing up (open refused): done */
    if (net_work_start(net_down_main, "net-down") == 0) return;
    net_down_free();
    net.work_done = !net.modem_on;
}

/* ---- Public API (game thread). Docs: src/net.h ---- */

int net_link_open(uint16_t local_port, const net_static_t *static_ip) {
    if (net.state == NET_L_STARTING) { net.close_pending = 0; return 0; }   /* asked again during the bring-up: it goes on (a close asked meanwhile is off) */
    if (net.state != NET_L_DOWN) return -1;
    memset(&net.static_ip, 0, sizeof net.static_ip);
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
        printf("NET link: up %s port %u after %lu ms%s, heap %ld KB used, %lu KB free\n", NET_LINK_NAME[net.type], (unsigned)net.port,
               (unsigned long)(net.t_up - net.t_open), net.type == NET_LINK_MODEM ? (net.ppp_thd ? ", ppp thread found" : ", ppp thread NOT found (32 KB stays)") : "",
               used_kb, (unsigned long)(net.free_up / 1024));
    } else {
        printf("NET link: failed, error %d after %lu ms\n", net.error, (unsigned long)(net_link_ms() - net.t_open));
    }
}

/* The link's state; prints its one serial row when the state is new (game thread, so the row never interleaves with the work thread). */
int net_link_state(void) {
    int st = net.state;
    if (st == NET_L_CLOSING) {
        if (!net.work_thd && !net.work_done) net_work_start(net_down_main, "net-down");   /* the start failed last frame: again */
        return net.work_done ? net_close_finish() : st;
    }
    if (net.close_pending && st != NET_L_STARTING) {   /* a close asked during the bring-up: its up / failed row first, then the close */
        if (st != net.reported) net_report(st);
        net_close_start();
        return net.state;
    }
    if (st == NET_L_UP && net.type == NET_LINK_MODEM && !modem_is_connected()) {   /* the line dropped (DreamPi hung up, ISP idle timeout) */
        net.error = NET_E_LINK_LOST;
        net.state = NET_L_FAILED;
    }
    st = net.state;   /* one read of the state from here on */
    if (st != net.reported && (st == NET_L_UP || st == NET_L_FAILED)) net_report(st);
    return net.state;
}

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

int net_link_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    struct sockaddr_in a;
    socklen_t al = sizeof a;
    if (net.state != NET_L_UP || net.sock < 0) return -1;
    const ssize_t n = recvfrom(net.sock, buf, cap, 0, (struct sockaddr *)&a, &al);
    if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    *ip = ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
    /* Optional MP directory proof; bounded copy only, crypto stays on worker.
     * Ordinary DCE packets and socket ownership retain the existing path. */
    extern int directory_publish_intercept(const void *,unsigned,uint32_t,uint16_t) __attribute__((weak));
    if(directory_publish_intercept&&directory_publish_intercept(buf,(unsigned)n,*ip,*port))return 0;
    return (int)n;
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
    net_close_start();
}
