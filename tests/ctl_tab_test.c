/* #442 SETTINGS > DEBUG > CONTROLLERS (dev images, read only): what Maple answered, live. A PantherDC as her b5 log saw it (0xffff3f00: every capability bit) on port A: the tab's notes carry the whole
 * answer for a photo (product name, raw buttons, the two sticks, the triggers, the verdict, the sub-devices); an empty port says so. The host data is what controls_dc.c writes on the console. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "menu_draw.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static const char *note_of(menu_t *m, int row) { m->page = PAGE_DEBUG; m->video_tab = VIDEO_TAB_CONTROLLERS; m->video_row = row; return menu_draw_video_note(m, VIDEO_TAB_CONTROLLERS, row); }

int main(void) {
    static menu_t m;
    menu_init(&m);
    menu_dev_image = 1;
    CHECK(video_tab_row_count[VIDEO_TAB_CONTROLLERS] == 6);
    CHECK(video_tab_rows[VIDEO_TAB_CONTROLLERS][0] == VROW_DEBUG_CTL_A && video_tab_rows[VIDEO_TAB_CONTROLLERS][5] == VROW_DEBUG_CTL_SUBS);
    /* nothing answered */
    memset(menu_ctl_port, 0, sizeof menu_ctl_port);
    menu_ctl_trusted = menu_ctl_seen = menu_ctl_second = 0;
    CHECK(strstr(note_of(&m, 0), "No device on this port."));
    CHECK(strstr(note_of(&m, 5), "No VMU"));
    /* her PantherDC on a USB4Maple: the word claims everything, the right stick does not move, a VMU in unit 1 */
    menu_ctl_port_t *p = &menu_ctl_port[0];
    p->present = 1; p->controller = 1; p->functions = 0x00000001u; p->caps = 0xffff3f00u; p->buttons = 0x0010u;
    strcpy(p->name, "Dreamcast PantherDC Controller");
    p->jx = 3; p->jy = -4; p->j2x = 0; p->j2y = 0; p->lt = 0; p->rt = 255;
    p->subf[0] = 0x0e000000u;
    menu_ctl_trusted = 0; menu_ctl_seen = 0; menu_ctl_second = 0;
    controls_second_stick_mode = STICK2_AUTO;
    const char *a = note_of(&m, 0);
    CHECK(strstr(a, "Dreamcast PantherDC Controller") && strstr(a, "B 0010") && strstr(a, "L 3 -4") && strstr(a, "R 0 0") && strstr(a, "T 0 255"));
    CHECK(strstr(note_of(&m, 1), "No device on this port."));   /* port B */
    const char *s = note_of(&m, 4);
    CHECK(strstr(s, "claims all") && strstr(s, "seen 0") && strstr(s, "mode AUTO"));
    CHECK(strstr(note_of(&m, 5), "A1 0E000000"));
    /* a dual analog pad: believed, the right stick seen moving, mode ON */
    p->caps = 0xfe063f00u; p->j2x = 90; menu_ctl_trusted = 1; menu_ctl_seen = 1; menu_ctl_second = 1; controls_second_stick_mode = STICK2_ON;
    CHECK(strstr(note_of(&m, 0), "R 90 0"));
    s = note_of(&m, 4);
    CHECK(strstr(s, "word ok") && strstr(s, "seen 1") && strstr(s, "mode ON"));
    /* a device that is not a controller shows its functions */
    p->controller = 0; p->functions = 0x00000e00u;
    CHECK(strstr(note_of(&m, 0), "functions 00000E00"));
    printf("ctl_tab_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
