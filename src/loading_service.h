/* Compose existing audio service with the MP session pump at a cooperative
 * loading boundary. No retained callback/state: changing or clearing audio
 * never removes networking. Campaign builds have no network reference.
 * This cannot service a long blocking I/O call or CPU-only load loop. */
#ifndef DCE_LOADING_SERVICE_H
#define DCE_LOADING_SERVICE_H
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "mp_net.h"
#endif
static inline void loading_service(void (*audio_tick)(void)) {
    if (audio_tick) audio_tick();
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    (void)mp_net_poll(0, 0);
#endif
}
#endif
