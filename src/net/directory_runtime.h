#ifndef DCE_DIRECTORY_RUNTIME_H
#define DCE_DIRECTORY_RUNTIME_H
#include "directory_browser.h"
#include "directory_response.h"
#include "directory_dce.h"
#include "directory_fetch.h"
/* Worker only; reads public configuration. */
int directory_runtime_endpoint(directory_endpoint_t *,unsigned protocol);
void directory_runtime_refresh(unsigned protocol);
void directory_runtime_poll(void);
void directory_runtime_cancel(void);
int directory_runtime_drained(void);
const directory_browser_view_t *directory_runtime_view(void);
/* Menu thread: a selected row could not start admission; the list was already released. */
void directory_runtime_fail(unsigned error);
/* Returns a copied authenticated entry only; transport-family admission is
 * still mandatory. Native key/token is NOT an IPv4 endpoint. */
int directory_runtime_select(unsigned row, directory_entry_t *);
int directory_runtime_select_dce(unsigned row,directory_dce_entry_t *);
#endif
