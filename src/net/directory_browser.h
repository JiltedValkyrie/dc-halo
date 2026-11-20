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
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    ,DB_ERR_CA /* public list: no trust anchor on the disc */
    ,DB_ERR_DNS /* public list: the list host's name did not resolve and the session has no address for it (the page reads as any unreachable list; the serial row names it) */
#endif
};
enum directory_browser_protocol { DB_PROTOCOL_DCE=1, DB_PROTOCOL_NATIVE=2 };
typedef struct {
    char id[17], name[33], map[33], mode[25];
    uint8_t players, capacity, joinable, protocol;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    uint16_t version; uint8_t reason, official; /* public list: enum crossplay_reason */
#endif
} directory_browser_row_t;
typedef struct directory_browser_view {
    directory_browser_row_t rows[DIRECTORY_BROWSER_ROWS];
    uint32_t revision;
    uint8_t state, error, count, protocol;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    uint16_t total; uint8_t page, pages, partial, feed_down; /* public list; pages 0 on a DCE list */
    uint8_t pins; /* public list: official servers this disc names (XPPINS.CFG), set at publish */
    uint8_t update_failed; /* public list: the page's own refetch failed, the rows shown are the last list that loaded */
#endif
} directory_browser_view_t;
#endif
