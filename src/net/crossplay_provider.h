/* The public game list behind the existing browser screen. Menu thread API; the
 * fetch runs on a worker that is drained before anything it uses is freed. All rows
 * live on the heap while the screen is open, and go when it closes: paging never
 * touches the network. Nothing here runs, or is allocated, until CROSSPLAY asks. */
#ifndef DCE_CROSSPLAY_PROVIDER_H
#define DCE_CROSSPLAY_PROVIDER_H
#include "crossplay_catalog.h"
#include "crossplay_fetch.h"
#include "directory_browser.h"
#define CROSSPLAY_PAGE_ROWS 8u
#define CROSSPLAY_REFRESH_MS 5000u /* REFRESH hammering does not reach the service: the list is fetched no faster than every 5 s (its own cache is 5 s) */
/* The list page fetches again by itself while it is shown (crossplay_provider_track), and the rows stay as they are until that fetch replaces them: a list that loaded
 * never greys out by age. The numbers are Chupathingy's own browser's (port/linux/src/browser.c at a693af69: LIST_INTERVAL 5 s, RETRY_INTERVAL 15 s after a failure,
 * LIST_STALE: the last good list is kept 90 s through failures, then dropped). A modem asks every 30 s (ours: the spec has no modem; a fetch is up to WARTHOG_BODY_MAX
 * 16,640 B plus about 300 B of headers, about 110 B a game). */
#define CROSSPLAY_AUTO_MS CROSSPLAY_REFRESH_MS
#define CROSSPLAY_AUTO_MODEM_MS 30000u
#define CROSSPLAY_RETRY_MS 15000u
#define CROSSPLAY_KEEP_MS 90000u
#if CROSSPLAY_PAGE_ROWS > DIRECTORY_BROWSER_ROWS
#error page must fit the browser view
#endif

void crossplay_provider_refresh(void);
void crossplay_provider_poll(void);
void crossplay_provider_cancel(void);  /* frees rows now; job follows once drained */
int crossplay_provider_drained(void);  /* no worker, no job memory */
const directory_browser_view_t *crossplay_provider_view(void);
/* The arranged list the page holds (pins first), read only, for the serial report; NULL when none. Valid until the next fetch publishes. */
const crossplay_row_t *crossplay_provider_list(unsigned *count);
int crossplay_provider_page(int delta); /* nonzero if the page moved */
/* Each frame on the screen: takes the row the cursor is on and returns where it should
 * be, following the same invite to its new page after a refresh. */
int crossplay_provider_track(int menu_row);
/* Copy of a joinable row; list row index on the current page. */
int crossplay_provider_select(unsigned row, crossplay_row_t *out);
void crossplay_provider_release(void); /* as cancel, but the link stays up for a join to take over */
/* A join that could not start after release: the screen says so (DB_ERROR, error) instead of an empty list with no
 * word, and REFRESH or B work as on any failed list. The link stays as release left it; B (cancel) closes it. */
void crossplay_provider_fail(int error);
uint32_t crossplay_provider_requests(void); /* fetches started since boot */
uint8_t crossplay_provider_hosting(unsigned row); /* the page row's CP_HOST_*, CP_HOST_NONE when the list does not say */

/* Platform seam: KOS in crossplay_provider_kos.c, a mock in the host test. */
enum { CROSSPLAY_LINK_DOWN, CROSSPLAY_LINK_OPENING, CROSSPLAY_LINK_UP, CROSSPLAY_LINK_FAILED };
int crossplay_platform_modem(void);      /* menu thread: the link that is up is a modem */
int crossplay_platform_link(void);       /* opens when down; returns state */
void crossplay_platform_link_close(void);
uint32_t crossplay_platform_ms(void);
int crossplay_platform_start(void *(*fn)(void *), void *arg, void **thread);
void crossplay_platform_join(void *thread);
int crossplay_platform_seed(void *context, uint8_t out[64], uint32_t *utc);
void crossplay_platform_entropy_note(void);   /* #423: a point in time the player chose (the JOIN press): timer_ns and the pad edges go into the local seed's mix (crossplay_provider_kos.c) */
int crossplay_platform_get(const crossplay_fetch_t *, crossplay_fetch_stats_t *);
void crossplay_platform_report(const crossplay_fetch_stats_t *, const crossplay_catalog_t *, int error,
                               uint32_t poll_max_us, uint32_t frame_max_us, uint32_t frames);
uint32_t crossplay_platform_us(void);
#endif
