/* Menu-owned view of authenticated directory results. Transport work never
 * writes menu_t; polling publishes a completed generation on the menu thread. */
#ifndef DCE_DIRECTORY_BROWSER_H
#define DCE_DIRECTORY_BROWSER_H
#include <stdint.h>
#define DIRECTORY_BROWSER_ROWS 16
enum directory_browser_state {
    DB_IDLE, DB_LOADING, DB_READY, DB_EMPTY, DB_ERROR, DB_CANCELLED,
    DB_STALE /* every listed row passed its signed lifetime: rows stay visible, none can join */
};
enum directory_browser_error {
    DB_ERR_NONE, DB_ERR_NETWORK, DB_ERR_VERIFY, DB_ERR_MEMORY,
    DB_ERR_ENTROPY, DB_ERR_CLOCK, DB_ERR_CONFIG, DB_ERR_PROTOCOL,
    DB_ERR_IDENTITY, DB_ERR_APPROVAL, DB_ERR_JOIN, DB_ERR_NOT_FOUND
};
enum directory_browser_protocol { DB_PROTOCOL_DCE=1, DB_PROTOCOL_NATIVE=2 };
typedef struct {
    char id[17], name[33], map[33], mode[25];
    uint8_t players, capacity, joinable, protocol;
} directory_browser_row_t;
typedef struct directory_browser_view {
    directory_browser_row_t rows[DIRECTORY_BROWSER_ROWS];
    uint32_t revision;
    uint8_t state, error, count, protocol;
} directory_browser_view_t;
#endif
