#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "controls_ui.h"

static void key(controls_input_t *in, unsigned usage) {
    in->keys[usage >> 3] |= (uint8_t)(1u << (usage & 7));
}

int main(void) {
    controls_input_t in = {0};
    unsigned previous = CONTROLS_UI_ALL;
    assert(controls_ui_edges(&in, &previous) == 0);
    key(&in, KEY_ENTER);
    assert(controls_ui_edges(&in, &previous) == CONTROLS_UI_ACCEPT);
    assert(controls_ui_edges(&in, &previous) == 0);
    memset(&in, 0, sizeof(in));
    assert(controls_ui_edges(&in, &previous) == 0);
    key(&in, KEY_SPACE);
    assert(controls_ui_edges(&in, &previous) == CONTROLS_UI_ACCEPT);

    /* A held menu-closing key must be released before either tutorial action. */
    const unsigned keys[] = { KEY_ENTER, KEY_SPACE, 0x2a };
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        memset(&in, 0, sizeof(in));
        key(&in, keys[i]);
        previous = CONTROLS_UI_ALL;
        assert(controls_ui_edges(&in, &previous) == 0);
        assert(controls_ui_edges(&in, &previous) == 0);
        memset(&in, 0, sizeof(in));
        assert(controls_ui_edges(&in, &previous) == 0);
        key(&in, keys[i]);
        assert(controls_ui_edges(&in, &previous) == (keys[i] == 0x2a ? CONTROLS_UI_BACK : CONTROLS_UI_ACCEPT));
    }
    for (unsigned pad = PAD_A; pad <= PAD_B; ++pad) {
        memset(&in, 0, sizeof(in));
        in.pad = 1u << pad;
        previous = CONTROLS_UI_ALL;
        assert(controls_ui_edges(&in, &previous) == 0);
        in.pad = 0;
        assert(controls_ui_edges(&in, &previous) == 0);
        in.pad = 1u << pad;
        assert(controls_ui_edges(&in, &previous) == (pad == PAD_A ? CONTROLS_UI_ACCEPT : CONTROLS_UI_BACK));
    }
    memset(&in, 0, sizeof(in));
    previous = 0;
    key(&in, KEY_ESCAPE);
    in.start = 1;
    assert(controls_ui_edges(&in, &previous) == 0); /* pause cannot answer tutorial */
    key(&in, 0x2a);
    key(&in, KEY_ENTER);
    assert(controls_ui_edges(&in, &previous) == CONTROLS_UI_ALL);

    assert(controls_ui_icon(28) == 0);
    assert(controls_ui_icon(29) == 1);
    assert(controls_ui_icon(22) == 22); /* Jump still uses the action binding */
    assert(!strcmp(controls_ui_icon_text(28, 1), "ENTER"));
    assert(!strcmp(controls_ui_icon_text(0, 1), "ENTER"));
    assert(!strcmp(controls_ui_icon_text(29, 1), "BACKSPACE"));
    assert(!strcmp(controls_ui_icon_text(1, 1), "BACKSPACE"));
    assert(!strcmp(controls_ui_icon_text(12, 1), "ESCAPE"));
    assert(controls_ui_icon_text(22, 1) == NULL);
    assert(controls_ui_icon_text(28, 0) == NULL); /* pad retains the A glyph */
    puts("controls_ui_test: ok");
    return 0;
}
