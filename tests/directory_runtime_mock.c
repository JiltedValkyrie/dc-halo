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
int directory_mock_stuck;   /* a list worker that never ends: DISCONNECT still closes the link after NET_CLOSE_WAIT_MS */
int directory_runtime_drained(void) { return !directory_mock_stuck; }
const directory_browser_view_t *directory_runtime_view(void) { return &view; }
void directory_runtime_fail(unsigned error) { view.state=DB_ERROR;view.error=(uint8_t)error;view.count=0;view.revision++; }
int directory_runtime_select(unsigned row,directory_entry_t *out) { (void)row;(void)out;return 0; }
int directory_runtime_select_dce(unsigned row,directory_dce_entry_t *out) {if(!selectable||row)return 0;*out=selected;selectable=0;return 1;}
void directory_publish_poll(const directory_publish_info_t *info) {(void)info;}
void directory_publish_stop(void) {}
int directory_publish_drained(void) {return 1;}
int directory_publish_idle(void) {return 1;}
static directory_setup_view_t setup;
static unsigned setup_target=DSET_READY,setup_delay,setup_left;
void directory_mock_setup(unsigned state,unsigned delay){setup_target=state;setup_delay=delay;}
uint32_t directory_setup_begin(int hosting) {
    (void)hosting;setup.generation++;setup.revision++;setup_left=setup_delay;
    setup.state=(uint8_t)(setup_left?DSET_CHECKING:setup_target);return setup.generation;
}
void directory_setup_poll(void) {if(setup_left&&!--setup_left){setup.state=(uint8_t)setup_target;setup.revision++;}}
void directory_setup_cancel(void) {setup_left=0;setup.state=DSET_CANCELLED;setup.why=DWHY_NONE;setup.revision++;}
void directory_setup_why_clear(void) {if(setup.why){setup.why=DWHY_NONE;setup.revision++;}}   /* #339 */
int directory_setup_drained(void) {return !setup_left;}
int directory_setup_device_changed(void) {return 0;}
const directory_setup_view_t *directory_setup_view(void) {return &setup;}
int directory_publish_failed(void) {return 0;}
/* Relay join seam: mode 0 no thread (direct path); mode 1 token; mode 2 refused. */
#include "net/directory_relay.h"
int directory_mock_relay;
static int relay_live,relay_cancelled;
int directory_relay_begin(const char id[17]) {(void)id;if(!directory_mock_relay)return -1;relay_live=1;relay_cancelled=0;return 0;}
int directory_relay_poll(directory_dce_join_t *out) {
    if(!relay_live)return 0;
    if(directory_mock_relay==1&&!relay_cancelled){memset(out,0,sizeof *out);out->ip=0xc0000207;out->port=5401;memset(out->token,9,16);return 1;}
    return directory_mock_relay==3?-2:-1;
}
int directory_relay_was_cancelled(void) {return relay_cancelled;}
void directory_relay_release(void) {relay_live=0;}
void directory_relay_cancel(void) {relay_cancelled=1;}
int directory_relay_drained(void) {return !relay_live;}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* Console setup seam (directory_console_kos.h, directory_platform.h): counts what menu_net.c starts; a started job finishes cleanly on its next poll,
 * so online_poll rechecks the card (directory_mock_setup's state) and resumes the action. */
#include "net/directory_console_kos.h"
void directory_platform_disarm(void);   /* net/directory_platform.h, which wants SERIAL_VERBOSE */
int directory_mock_console_begun[2],directory_mock_console_hosting,directory_mock_disarmed;
static int console_live;
int directory_console_begin(int gather,int hosting) {
    directory_mock_console_begun[gather!=0]++;directory_mock_console_hosting=hosting;console_live=1;
    directory_setup_present(DSET_CONNECTING,0);   /* #271: the key is made silently, no gather state */return 1;
}
int directory_console_poll(void) {if(!console_live)return 0;console_live=0;return 1;}
void directory_console_cancel(void) {console_live=0;}
int directory_console_active(void) {return console_live;}
int directory_mock_disc_configured=1;   /* #423: 0 = a disc without DIRDCE.CFG */
int directory_console_disc_configured(void) {return directory_mock_disc_configured;}
void directory_platform_disarm(void) {directory_mock_disarmed++;}
void directory_setup_present(uint8_t state,uint8_t needed) {setup.state=state;setup.needed=needed;setup.revision++;}
#endif
