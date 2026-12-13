/* Network log (bbalog.h). While the DEBUG row is ON, every line the console prints goes out
 * as UDP to port BBALOG_PORT from the Broadband Adapter: a broadcast that any UDP listener on
 * the same network reads, or, when the build names one PC (NET_LOG_TARGET in config.local),
 * to that PC's address. Unicast reaches a PC on Wi-Fi when the router does not pass
 * broadcasts from its wired ports; with NET_LOG_TARGET_MAC also set, the Ethernet frame goes
 * to that PC's adapter instead of to everyone. The adapter and its buffers (about 115 KB of
 * heap) are taken only while the row is ON. Text printed while the adapter cannot send
 * waits in a 4 KB ring, and the oldest text goes first when the ring is full.
 *
 * The campaign program has no network stack: its link sends the driver's received packets
 * to __wrap_net_input (dropped) and its registration to __wrap_net_reg_device (kept here).
 * The multiplayer program shares the adapter with its online link through net_kos.c. */
#include "bbalog.h"

#if defined(NET_LOG) && NET_LOG

#include <stdint.h>
#include <stdio.h>
#include <dc/fs_dcload.h>
#include <dc/net/broadband_adapter.h>
#include <kos/dbgio.h>
#include <kos/irq.h>
#include <kos/mutex.h>
#include "dce_mem.h"
#include "serial_out.h"

#define BBALOG_RING_BYTES 4096u
#define BBALOG_RING_MASK (BBALOG_RING_BYTES - 1u)
#define BBALOG_PAYLOAD_MAX 1024u
#define BBALOG_PORT 31313u
#define BBALOG_HEAP_KB 115
#define BBALOG_DEVICE "bbalog"

#define ETH_HEADER_BYTES 14u
#define IP_HEADER_BYTES 20u
#define UDP_HEADER_BYTES 8u
#define BBALOG_HEADER_BYTES (ETH_HEADER_BYTES + IP_HEADER_BYTES + UDP_HEADER_BYTES)
#define BBALOG_FRAME_BYTES (BBALOG_HEADER_BYTES + BBALOG_PAYLOAD_MAX)
#define MAC_BYTES 6u
#define IP_ADDRESS_BYTES 4u
#define BROADCAST_BYTE 0xffu
#define ETH_TYPE_IPV4 0x0800u
#define IP_VERSION_AND_LENGTH 0x45u
#define IP_TIME_TO_LIVE 64u
#define IP_PROTOCOL_UDP 17u

/* Byte offsets inside the frame (AT_*) */
#define AT_ETH_DEST 0u
#define AT_ETH_SOURCE 6u
#define AT_ETH_TYPE 12u
#define AT_IP_START ETH_HEADER_BYTES
#define AT_IP_TOTAL_LENGTH (AT_IP_START + 2u)
#define AT_IP_TTL (AT_IP_START + 8u)
#define AT_IP_PROTOCOL (AT_IP_START + 9u)
#define AT_IP_CHECKSUM (AT_IP_START + 10u)
#define AT_IP_SOURCE (AT_IP_START + 12u)
#define AT_IP_DEST (AT_IP_START + 16u)
#define AT_UDP_START (AT_IP_START + IP_HEADER_BYTES)
#define AT_UDP_SOURCE_PORT AT_UDP_START
#define AT_UDP_DEST_PORT (AT_UDP_START + 2u)
#define AT_UDP_LENGTH (AT_UDP_START + 4u)
#define AT_UDP_CHECKSUM (AT_UDP_START + 6u)

/* The PC the log goes to; broadcast when the build names none. */
#ifdef BBALOG_TARGET_IP
#define BBALOG_UNICAST 1
static const uint8_t bbalog_target_ip[IP_ADDRESS_BYTES] = { BBALOG_TARGET_IP };
#else
#define BBALOG_UNICAST 0
#endif
#ifdef BBALOG_TARGET_MAC
static const uint8_t bbalog_target_mac[MAC_BYTES] = { BBALOG_TARGET_MAC };
#endif

static uint8_t bbalog_ring[BBALOG_RING_BYTES] __attribute__((aligned(32)));
static uint8_t bbalog_frame[BBALOG_FRAME_BYTES] __attribute__((aligned(32)));
static uint32_t bbalog_head;
static uint32_t bbalog_tail;
static uint32_t bbalog_lost_bytes;
static int bbalog_sending;
static int bbalog_status = BBALOG_OFF;
static const char *bbalog_previous_device;
static mutex_t bbalog_lock = RECURSIVE_MUTEX_INITIALIZER;

#if !DCE_MULTIPLAYER
static netif_t *bbalog_dev;
static int bbalog_registered;

int __wrap_net_input(netif_t *dev, const uint8_t *data, int len);
int __wrap_net_reg_device(netif_t *dev);

/* The campaign link's net_input: no network stack, so every received packet is dropped. */
int __wrap_net_input(netif_t *dev, const uint8_t *data, int len)
{
    (void)dev;
    (void)data;
    (void)len;
    return 0;
}

/* The campaign link's net_reg_device: the adapter is kept here, not in a device list. */
int __wrap_net_reg_device(netif_t *dev)
{
    bbalog_dev = dev;
    return 0;
}

/* bba_init registers the adapter's static interface: once only. */
static int bbalog_adapter_start(void)
{
    if (!bbalog_registered) {
        if (bba_init() < 0)
            return BBALOG_NO_ADAPTER;
        bbalog_registered = 1;
    }
    if (!bbalog_dev)
        return BBALOG_NO_ADAPTER;
    if (bbalog_dev->if_init(bbalog_dev) < 0)
        return BBALOG_NO_ADAPTER;
    if (bbalog_dev->if_start(bbalog_dev) < 0) {
        bbalog_dev->if_shutdown(bbalog_dev);
        return BBALOG_NO_ADAPTER;
    }
    return BBALOG_ON;
}

static void bbalog_adapter_stop(void)
{
    if (bbalog_dev->flags & NETIF_RUNNING)
        bbalog_dev->if_stop(bbalog_dev);
    if (bbalog_dev->flags & NETIF_INITIALIZED)
        bbalog_dev->if_shutdown(bbalog_dev);
}

static netif_t *bbalog_adapter(void)
{
    return bbalog_dev;
}
#else
static int bbalog_adapter_start(void)
{
    return bba_log_adapter_start();
}

static void bbalog_adapter_stop(void)
{
    bba_log_adapter_stop();
}

static netif_t *bbalog_adapter(void)
{
    return bba_log_adapter();
}
#endif

static void bbalog_put16(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)(value >> 8);
    at[1] = (uint8_t)value;
}

static uint32_t bbalog_ip_checksum(const uint8_t *header)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < IP_HEADER_BYTES; i += 2u)
        sum += ((uint32_t)header[i] << 8) | header[i + 1u];
    while (sum >> 16)
        sum = (sum & 0xffffu) + (sum >> 16);
    return ~sum & 0xffffu;
}

/* The Ethernet and IP destinations: the named PC, or everyone. */
static void bbalog_fill_destination(uint8_t *f)
{
#ifdef BBALOG_TARGET_MAC
    dce_memcpy(f + AT_ETH_DEST, bbalog_target_mac, MAC_BYTES);
#else
    dce_memset(f + AT_ETH_DEST, BROADCAST_BYTE, MAC_BYTES);
#endif
#if BBALOG_UNICAST
    dce_memcpy(f + AT_IP_DEST, bbalog_target_ip, IP_ADDRESS_BYTES);
#else
    dce_memset(f + AT_IP_DEST, BROADCAST_BYTE, IP_ADDRESS_BYTES);
#endif
}

/* Ethernet, IPv4 and UDP headers for `payload` bytes; no UDP checksum. */
static void bbalog_fill_header(const netif_t *dev, uint32_t payload)
{
    uint8_t *f = bbalog_frame;
    dce_memset(f, 0, BBALOG_HEADER_BYTES);
    bbalog_fill_destination(f);
    dce_memcpy(f + AT_ETH_SOURCE, dev->mac_addr, MAC_BYTES);
    bbalog_put16(f + AT_ETH_TYPE, ETH_TYPE_IPV4);
    f[AT_IP_START] = IP_VERSION_AND_LENGTH;
    bbalog_put16(f + AT_IP_TOTAL_LENGTH, IP_HEADER_BYTES + UDP_HEADER_BYTES + payload);
    f[AT_IP_TTL] = IP_TIME_TO_LIVE;
    f[AT_IP_PROTOCOL] = IP_PROTOCOL_UDP;
    dce_memcpy(f + AT_IP_SOURCE, dev->ip_addr, IP_ADDRESS_BYTES);
    bbalog_put16(f + AT_IP_CHECKSUM, bbalog_ip_checksum(f + AT_IP_START));
    bbalog_put16(f + AT_UDP_SOURCE_PORT, BBALOG_PORT);
    bbalog_put16(f + AT_UDP_DEST_PORT, BBALOG_PORT);
    bbalog_put16(f + AT_UDP_LENGTH, UDP_HEADER_BYTES + payload);
}

/* Copies up to one frame of text out of the ring, without taking it. */
static uint32_t bbalog_ring_peek(void)
{
    uint32_t count = 0;
    uint32_t at = bbalog_tail;
    while (at != bbalog_head && count < BBALOG_PAYLOAD_MAX) {
        bbalog_frame[BBALOG_HEADER_BYTES + count] = bbalog_ring[at];
        at = (at + 1u) & BBALOG_RING_MASK;
        count++;
    }
    return count;
}

/* Adds text; when the ring is full, the oldest byte goes. */
static void bbalog_ring_put(const uint8_t *data, int len)
{
    for (int i = 0; i < len; i++) {
        const uint32_t next = (bbalog_head + 1u) & BBALOG_RING_MASK;
        if (next == bbalog_tail) {
            bbalog_tail = (bbalog_tail + 1u) & BBALOG_RING_MASK;
            bbalog_lost_bytes++;
        }
        bbalog_ring[bbalog_head] = data[i];
        bbalog_head = next;
    }
}

/* Sends the ring while the adapter takes frames; what it refuses waits for the next line. */
static void bbalog_flush_ring(void)
{
    netif_t *dev = bbalog_adapter();
    if (!dev || !(dev->flags & NETIF_RUNNING))
        return;
    bbalog_sending = 1;
    while (bbalog_tail != bbalog_head) {
        const uint32_t payload = bbalog_ring_peek();
        bbalog_fill_header(dev, payload);
        const int frame_bytes = (int)(BBALOG_HEADER_BYTES + payload);
        if (bba_tx(bbalog_frame, frame_bytes, BBA_TX_NOWAIT) != BBA_TX_OK)
            break;
        bbalog_tail = (bbalog_tail + payload) & BBALOG_RING_MASK;
    }
    bbalog_sending = 0;
}

/* dbgio: text printed inside an interrupt is not sent; text the driver prints while a
 * frame goes out waits in the ring. */
static int bbalog_write_buffer(const uint8_t *data, int len, int xlat)
{
    (void)xlat;
    if (irq_inside_int())
        return len;
    mutex_lock(&bbalog_lock);
    bbalog_ring_put(data, len);
    if (!bbalog_sending)
        bbalog_flush_ring();
    mutex_unlock(&bbalog_lock);
    return len;
}

static int bbalog_flush(void)
{
    if (irq_inside_int())
        return 0;
    mutex_lock(&bbalog_lock);
    if (!bbalog_sending)
        bbalog_flush_ring();
    mutex_unlock(&bbalog_lock);
    return 0;
}

static int bbalog_detected(void)
{
    return 1;
}

static int bbalog_no_op(void)
{
    return 0;
}

static int bbalog_set_irq_usage(int mode)
{
    (void)mode;
    return 0;
}

static int bbalog_read_buffer(uint8_t *data, int len)
{
    (void)data;
    (void)len;
    return -1;
}

static dbgio_handler_t bbalog_handler = {
    .name = BBALOG_DEVICE,
    .detected = bbalog_detected,
    .init = bbalog_no_op,
    .shutdown = bbalog_no_op,
    .set_irq_usage = bbalog_set_irq_usage,
    .flush = bbalog_flush,
    .write_buffer = bbalog_write_buffer,
    .read_buffer = bbalog_read_buffer,
};

static void bbalog_start(void)
{
    if (dcload_type == DCLOAD_TYPE_IP) {
        bbalog_status = BBALOG_DCLOAD;
        return;
    }
    bbalog_status = bbalog_adapter_start();
    if (bbalog_status != BBALOG_ON)
        return;
    bbalog_head = 0;
    bbalog_tail = 0;
    bbalog_lost_bytes = 0;
    bbalog_previous_device = dbgio_dev_get();
    dbgio_add_handler(&bbalog_handler);
    dbgio_dev_select(BBALOG_DEVICE);
    serial_out_floor(SERIAL_FULL);   /* a serial-OFF image turns dbgio off for every device */
    const uint8_t *ip = bbalog_adapter()->ip_addr;
    const char *mode = BBALOG_UNICAST ? "unicast" : "broadcast";
    printf("BBALOG on: UDP %s port %u from %u.%u.%u.%u, adapter uses about %d KB of heap\n",
           mode, BBALOG_PORT, ip[0], ip[1], ip[2], ip[3], BBALOG_HEAP_KB);
}

static void bbalog_stop(void)
{
    printf("BBALOG off: %lu bytes lost to a full ring\n", (unsigned long)bbalog_lost_bytes);
    mutex_lock(&bbalog_lock);
    serial_out_floor(SERIAL_OFF);
    if (bbalog_previous_device)
        dbgio_dev_select(bbalog_previous_device);
    dbgio_remove_handler(&bbalog_handler);
    bbalog_adapter_stop();
    mutex_unlock(&bbalog_lock);
    bbalog_status = BBALOG_OFF;
}

void bbalog_set(int on)
{
    if (on && bbalog_status != BBALOG_ON)
        bbalog_start();
    else if (!on && bbalog_status == BBALOG_ON)
        bbalog_stop();
    else if (!on)
        bbalog_status = BBALOG_OFF;
}

int bbalog_state(void)
{
    return bbalog_status;
}

#endif
