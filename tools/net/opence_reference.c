/* Host-only oracle. Compile with the pinned, unmodified OpenCE codec sources.
 * generated_layout.h contains structs extracted from that same source revision.
 * Synthetic bytes only; this is not an OpenCE server or a gameplay simulation. */
#include "cseries.h"
#include "bungie_net/common/message_header.h"
#include "networking/network_messages.h"
#include "generated_layout.h"

char temporary[4096];
char *csprintf(char *out, const char *format, ...) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(out, 4096, format, ap);
    va_end(ap);
    return out;
}
void error(long level, const char *format, ...) {
    va_list ap;
    (void)level;
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
}
unsigned long system_milliseconds(void) { return 1; }

_Static_assert(sizeof(long) == 4 && sizeof(void *) == 4 && sizeof(wchar_t) == 2,
               "reference needs the upstream 32-bit ABI and UTF-16 wchar_t");
_Static_assert(sizeof(struct message_server_game_advertise) == 276, "advertisement ABI");
_Static_assert(offsetof(struct message_server_game_advertise, port) == 52, "port offset");
_Static_assert(offsetof(struct message_server_game_advertise, __unknown5A) == 90, "native version offset");
_Static_assert(offsetof(struct message_server_game_advertise, map) == 116, "map offset");
_Static_assert(offsetof(struct message_server_game_advertise, engine_type) == 248, "counts offset");

static int unhex(const char *text, byte *out, size_t cap) {
    size_t n = strlen(text);
    if (n % 2 || n / 2 > cap) return -1;
    for (size_t i = 0; i < n / 2; ++i) {
        unsigned value;
        if (!isxdigit((unsigned char)text[i * 2]) || !isxdigit((unsigned char)text[i * 2 + 1])
            || sscanf(text + i * 2, "%2x", &value) != 1) return -1;
        out[i] = (byte)value;
    }
    return (int)(n / 2);
}
static void hex(const byte *data, size_t n) {
    for (size_t i = 0; i < n; ++i) printf("%02x", data[i]);
    putchar('\n');
}
static int emit(enum network_game_message_type type, void *decoded, short size) {
    word *message = create_network_game_message(type, decoded, size);
    if (!message) return 3;
    size_t length = GET_MESSAGE_SIZE(*message);
    byte_swap_message_header(message, _byte_order_network);
    hex((byte *)message, length);
    return 0;
}
int main(int argc, char **argv) {
    /* No mutation of an upstream checkout, network socket or game asset. */
    initialize_network_game_packets();
    if (argc == 4 && !strcmp(argv[1], "search")) {
        struct message_client_broadcast_game_search search = {0};
        search.port = (word)strtoul(argv[2], NULL, 10);
        search.version = HALO_PORT_NETWORK_GAME_MESSAGE_VERSION;
        if (unhex(argv[3], search.nonce, 8) != 8 || !search.port) return 2;
        return emit(_message_client_broadcast_game_search, &search, sizeof(search));
    }
    if (argc == 3 && !strcmp(argv[1], "advertise")) {
        struct message_server_game_advertise ad = {0};
        if (unhex(argv[2], ad.client_nonce, 8) != 8) return 2;
        ad.port = 5150;
        ad.version = HALO_PORT_NETWORK_GAME_MESSAGE_VERSION;
        ad.game_name[0] = 'S'; ad.game_name[1] = '2'; ad.game_name[2] = 0x03A9;
        ad.__unknown5A[HALO_PORT_ADVERTISED_VERSION_OFFSET] = HALO_PORT_NETWORK_VERSION & 255;
        ad.__unknown5A[HALO_PORT_ADVERTISED_VERSION_OFFSET + 1] = HALO_PORT_NETWORK_VERSION >> 8;
        ad.__unknown5A[HALO_PORT_ADVERTISED_FLAGS_OFFSET] = 5; /* distributed + dedicated */
        ad.map.version = 7;
        strcpy(ad.map.name, "synthetic_codec_fixture");
        ad.engine_type = 2; ad.machine_count = 2; ad.player_count = 1;
        ad.maximum_player_count = 8; ad.unknown100 = 25; ad.flags = 2;
        return emit(_message_server_game_advertise, &ad, sizeof(ad));
    }
    if (argc == 3 && !strcmp(argv[1], "decode-search")) {
        byte data[4096] = {0};
        struct message_client_broadcast_game_search search = {0};
        int length = unhex(argv[2], data, sizeof(data));
        if (length < 4) return 2;
        byte_swap_message_header((word *)data, _byte_order_host);
        if (GET_MESSAGE_SIZE(*(word *)data) != length || GET_MESSAGE_TYPE(*(word *)data) != 3
            || GET_MESSAGE_FLAGS(*(word *)data)) return 2;
        short size = (short)(length - 2), type = _message_client_broadcast_game_search;
        short version = HALO_PORT_NETWORK_GAME_MESSAGE_VERSION;
        if (!decode_network_game_message(&search, data + 2, &size, &type, &version, 0)
            || type != _message_client_broadcast_game_search) return 3;
        printf("%u %d %d ", search.port, search.version, version);
        hex(search.nonce, sizeof(search.nonce));
        return 0;
    }
    fputs("expected search PORT NONCE, advertise NONCE or decode-search HEX\n", stderr);
    return 2;
}
