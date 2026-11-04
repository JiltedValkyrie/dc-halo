/* Session tests mock only asynchronous directory service. Real HTTP, seed,
 * signature and TLS paths have dedicated runtime tests. */
#include "net/directory_runtime.h"
#include "net/directory_publish.h"
#include "net/directory_setup.h"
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
void directory_runtime_fail(unsigned error) { view.state=DB_ERROR;view.error=(uint8_t)error;view.count=0;view.revision++; }
int directory_runtime_select(unsigned row,directory_entry_t *out) { (void)row;(void)out;return 0; }
int directory_runtime_select_dce(unsigned row,directory_dce_entry_t *out) {if(!selectable||row)return 0;*out=selected;selectable=0;return 1;}
void directory_publish_poll(const directory_publish_info_t *info) {(void)info;}
void directory_publish_stop(void) {}
int directory_publish_drained(void) {return 1;}
static directory_setup_view_t setup;
static unsigned setup_target=DSET_READY,setup_delay,setup_left;
void directory_mock_setup(unsigned state,unsigned delay){setup_target=state;setup_delay=delay;}
uint32_t directory_setup_begin(int hosting) {
    (void)hosting;setup.generation++;setup.revision++;setup_left=setup_delay;
    setup.state=(uint8_t)(setup_left?DSET_CHECKING:setup_target);return setup.generation;
}
void directory_setup_poll(void) {if(setup_left&&!--setup_left){setup.state=(uint8_t)setup_target;setup.revision++;}}
void directory_setup_cancel(void) {setup_left=0;setup.state=DSET_CANCELLED;setup.revision++;}
int directory_setup_drained(void) {return !setup_left;}
int directory_setup_device_changed(void) {return 0;}
const directory_setup_view_t *directory_setup_view(void) {return &setup;}
