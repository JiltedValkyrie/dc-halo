/* Host spike only: exercise the unmodified DC v1 session over real OS UDP.
 * One session per process. Not part of any game Makefile; RAM/VRAM/AICA 0 B
 * in the Dreamcast executable. No game or OpenCE peer is simulated here. */
#include "net_proto.h"

#ifdef _WIN32
#define PROBE_API __declspec(dllexport)
#else
#define PROBE_API __attribute__((visibility("default")))
#endif

static net_session_t session;

PROBE_API void pvp_init(int role, uint32_t build, uint32_t peer_ip, uint16_t port) {
    const net_match_t match = {1, 0, 1, 10, 0x13579BDFu, 0xA5A51234u};
    net_session_init(&session, role, 1, build, peer_ip, port, 0);
    net_session_protocol(&session, NET_PROTO_LEGACY);
    if (role == NET_ROLE_HOST) net_session_set_match(&session, &match);
}

PROBE_API unsigned pvp_tick(uint32_t now, uint8_t *out) {
    return net_session_tick(&session, now, out);
}

/* Copy accepted data out of the receive buffer, whose lifetime is the call. */
PROBE_API int pvp_recv(const uint8_t *packet, unsigned size, uint32_t ip,
                      uint16_t port, uint32_t now, int *kind,
                      uint8_t *data, unsigned *data_size,
                      uint8_t *reply, unsigned *reply_size) {
    const uint8_t *payload = 0;
    int result = net_session_recv(&session, packet, size, ip, port, now,
                                 kind, &payload, data_size, reply, reply_size);
    if (result == NET_RX_DATA && *data_size) memcpy(data, payload, *data_size);
    return result;
}

PROBE_API unsigned pvp_data(int kind, const uint8_t *data, unsigned size,
                            uint8_t *out) {
    if (session.state != NET_S_JOINED) return 0;
    if ((session.role == NET_ROLE_HOST && kind != NET_K_SNAP) ||
        (session.role == NET_ROLE_GUEST && kind != NET_K_INPUT)) return 0;
    return net_session_wrap(&session, kind, data, size, out);
}

PROBE_API unsigned pvp_bye(int reason, uint8_t *out) {
    return net_session_bye(&session, reason, out);
}

PROBE_API unsigned pvp_state(void) { return session.state; }
PROBE_API unsigned pvp_reason(void) { return session.reason; }
PROBE_API uint32_t pvp_peer_ip(void) { return session.peer_ip; }
PROBE_API unsigned pvp_peer_port(void) { return session.peer_port; }
PROBE_API uint32_t pvp_map_crc(void) { return session.match.map_crc; }
PROBE_API unsigned pvp_session_bytes(void) { return sizeof session; }
PROBE_API unsigned pvp_packet_cap(void) { return NET_MAX_PACKET; }
PROBE_API unsigned pvp_payload_cap(void) { return NET_MAX_PAYLOAD; }
