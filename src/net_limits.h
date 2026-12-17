/* Who fits a network match (2026-11-05: any modem in the match applies the dial-up limits: 4 players no vehicles, or 2 players with vehicles; bots count).
 * Numbers: docs/archive/multiplayer/NET_PROTOCOL.md "Player limits". A modem host takes one guest: two guests are over 33.6k in both directions (calculated).
 * F-DC-HOST-BBA-LIST (2026-11-23): a modem HOSTS 1 vs 1 only (NET_LIMIT_ONE_V_ONE: no bots, the menu sets SLAYER, score 10, no vehicles); a BBA host takes modem players only when it
 * ALLOWs them (net_limit_modem_ok), and then runs the dial-up limits from the start (the host passes allow as "a modem is in the match": net_play_limit_flags).
 * Pure, no state. The host judges at every HELLO and at START; the listing only saves a modem client the walk. Host tested by tests/net_limits_test.c. */
#ifndef DCE_NET_LIMITS_H
#define DCE_NET_LIMITS_H
#include "net.h"
#include "net_proto.h"

enum { NET_LIMIT_DIALUP = 1u, NET_LIMIT_VEHICLES = 2u, NET_LIMIT_ONE_V_ONE = 32u };
/* ROSTER flags bits 2-4: the match's vehicle set (mp_vehicles.h MP_VEH_SET_*) while NET_LIMIT_VEHICLES is set, so both ends load and place the same. A listing carries bits 0-1 only.
 * Bit 5 (ONE_V_ONE) is the modem host's room: 2 players of any kind, bots included; ROSTER only, a guest ignores it. */
#define NET_LIMIT_SET_SHIFT 2u
#define NET_LIMIT_LISTING_MASK (NET_LIMIT_DIALUP | NET_LIMIT_VEHICLES)
static inline unsigned net_limit_vehicle_set(unsigned flags) { return flags >> NET_LIMIT_SET_SHIFT & 7u; }
#define NET_LIMIT_DIALUP_PLAYERS 4u
#define NET_LIMIT_DIALUP_VEHICLE_PLAYERS 2u
#define NET_LIMIT_MODEM_HOST_HUMANS 2u

/* players of any kind allowed under these flags */
static inline unsigned net_limit_total(unsigned flags) {
    if (flags & NET_LIMIT_ONE_V_ONE) return 2u;
    if (!(flags & NET_LIMIT_DIALUP)) return NET_MAX_PLAYERS;
    return flags & NET_LIMIT_VEHICLES ? NET_LIMIT_DIALUP_VEHICLE_PLAYERS : NET_LIMIT_DIALUP_PLAYERS;
}
/* consoles allowed, host included */
static inline unsigned net_limit_humans(int host_link, unsigned flags) {
    const unsigned total = net_limit_total(flags), link = host_link == NET_LINK_MODEM ? NET_LIMIT_MODEM_HOST_HUMANS : NET_MAX_HUMANS;
    return total < link ? total : link;
}
/* the lobby's flags: one modem anywhere is the mode. vehicles: 0 none, else 1 + the set */
static inline unsigned net_limit_flags(int host_link, int any_guest_modem, int vehicles) {
    return (host_link == NET_LINK_MODEM || any_guest_modem ? NET_LIMIT_DIALUP : 0u) | (host_link == NET_LINK_MODEM ? NET_LIMIT_ONE_V_ONE : 0u) | (vehicles ? NET_LIMIT_VEHICLES | (unsigned)(vehicles - 1) << NET_LIMIT_SET_SHIFT : 0u);
}
/* HELLO of a new console: 1 take it (the mode applies if it is on a modem), 0 REJECT FULL. humans counts the host. */
static inline int net_limit_admit(int host_link, unsigned humans, int joiner_link, unsigned flags) {
    if (joiner_link == NET_LINK_MODEM) flags |= NET_LIMIT_DIALUP;
    return humans < net_limit_humans(host_link, flags);
}
/* A modem joiner on a BBA host needs the host's ALLOW MODEM; a modem host takes whoever fits (it is 1 vs 1 whatever the guest's link is). 1 take, 0 REJECT FULL. */
static inline int net_limit_modem_ok(int host_link, int joiner_link, int allow_modem) { return joiner_link != NET_LINK_MODEM || host_link == NET_LINK_MODEM || allow_modem; }
/* bots at START: the host's wish, trimmed so the total stays inside */
static inline unsigned net_limit_bots(unsigned wanted, unsigned humans, unsigned flags) {
    const unsigned total = net_limit_total(flags), room = total > humans ? total - humans : 0u;
    return wanted < room ? wanted : room;
}
/* a listed row, as this client sees it: flags and capacity from the row */
static inline int net_limit_row_open(unsigned players, unsigned capacity, unsigned flags, int client_link) {
    if (client_link == NET_LINK_MODEM) flags |= NET_LIMIT_DIALUP;
    const unsigned total = net_limit_total(flags);
    return players < (capacity < total ? capacity : total);
}
/* A W5500 (serial port Ethernet) console hosts 8 players at most and joins rooms of 16 at most. A BBA keeps the full limits. */
#define NET_LIMIT_W5500_HOST_HUMANS 8u
#define NET_LIMIT_W5500_CLIENT_ROOM 16u
static inline unsigned net_limit_w5500_host(unsigned cap, int w5500) {
    return w5500 && cap > NET_LIMIT_W5500_HOST_HUMANS ? NET_LIMIT_W5500_HOST_HUMANS : cap;
}
static inline int net_limit_w5500_room_ok(unsigned capacity, int w5500) {
    return !w5500 || capacity <= NET_LIMIT_W5500_CLIENT_ROOM;
}
#endif
