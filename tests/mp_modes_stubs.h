/* Tests that lift match code out of level.c run Slayer: the CTF and Oddball hooks are off (F-NET-MODES, tests/test_net_modes.py). */
#ifndef MP_MODES_STUBS_H
#define MP_MODES_STUBS_H
#include "mp_net_modes.h"
#define mp_level_mode_online(r) ((void)(r), 0)
#define mp_level_holds(r, p) ((void)(r), (void)(p), 0)
#define mp_level_mode_speed(r, p) ((void)(r), (void)(p), 1.0f)
#define mp_level_mode_died(r, p, k) ((void)(r), (void)(p), (void)(k))
#define mp_level_guest_mode(r, s, m) ((void)(r), (void)(s), (void)(m))
#define mp_level_mode_put(r, o, g, n) ((void)(r), (void)(o), (void)(g), (void)(n), 0u)
#endif
