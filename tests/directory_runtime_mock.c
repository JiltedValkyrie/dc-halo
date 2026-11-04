/* Session tests mock only asynchronous directory service. Real HTTP, seed,
 * signature and TLS paths have dedicated runtime tests. */
#include "net/directory_runtime.h"
#include "net/directory_publish.h"
#include <string.h>
static directory_browser_view_t view;
static directory_dce_entry_t selected;
static int selectable;
void directory_mock_selected(const directory_dce_entry_t *entry) {selected=*entry;selectable=1;}
void directory_runtime_refresh(unsigned protocol) { view.protocol=(uint8_t)protocol;view.state=DB_EMPTY;view.count=0;view.revision++; }
void directory_runtime_poll(void) {}
void directory_runtime_cancel(void) { view.state=DB_CANCELLED;view.count=0;view.revision++; }
int directory_runtime_drained(void) { return 1; }
const directory_browser_view_t *directory_runtime_view(void) { return &view; }
int directory_runtime_select(unsigned row,directory_entry_t *out) { (void)row;(void)out;return 0; }
int directory_runtime_select_dce(unsigned row,directory_dce_entry_t *out) {if(!selectable||row)return 0;*out=selected;selectable=0;return 1;}
void directory_publish_poll(const directory_publish_info_t *info) {(void)info;}
void directory_publish_stop(void) {}
int directory_publish_drained(void) {return 1;}
