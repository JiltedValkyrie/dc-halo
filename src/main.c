/* Dreamcast menu frontend; local-disc music is streamed by audio.c. */
#include <kos.h>
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "audio.h"
#include "scene.h"
#include "level.h"
#include "video.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define W 640
#define H 480
static uint16_t backdrop[W * H] __attribute__((aligned(32)));
static uint16_t frame[W * H] __attribute__((aligned(32)));

static uint16_t rgb(unsigned r, unsigned g, unsigned b) {
    return 0xf000 | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
}

static void background(void) {
    unsigned seed = 42;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            backdrop[y * W + x] = rgb(3 + y / 80, 8 + y / 40, 18 + y / 18);
    for (int i = 0; i < 360; ++i) {
        seed = seed * 1664525u + 1013904223u;
        unsigned x = (seed >> 8) % W;
        seed = seed * 1664525u + 1013904223u;
        unsigned y = (seed >> 8) % H;
        backdrop[y * W + x] = rgb(90, 130, 155);
    }
    /* Tilted orbital ring, generated once instead of shipping artwork. */
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = x - 445.0f, dy = y - 235.0f;
            float u = dx * 0.91f + dy * 0.415f;
            float v = -dx * 0.415f + dy * 0.91f;
            float r = u*u / (112.0f*112.0f) + v*v / (268.0f*268.0f);
            if (r > 0.83f && r < 1.0f) {
                unsigned light = 65 + (unsigned)((1.0f-r) * 600);
                backdrop[y*W+x] = rgb(light / 2, light, light + 35);
            }
        }
    }
}

static void text(int x, int y, const char *s, uint16_t color) {
    bfont_draw_str_ex(frame + y * W + x, W, color, 0, 16, false, s);
}

static void title(int compact) {
    if (scene_logo_ready()) {
        text(64,compact ? 116 : 228,"DREAMCAST EVOLVED",rgb(160,205,235));
        return;
    }
    static uint16_t glyphs[48 * 24];
    static int loaded;
    if (!loaded) {
        bfont_draw_str_ex(glyphs, 48, rgb(210, 235, 250), 0, 16, false, "HALO");
        loaded = 1;
    }
    int height = compact ? 2 : 3;
    int top = compact ? 40 : 88;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 48; ++x)
            if (glyphs[y * 48 + x])
                for (int sy = 0; sy < height; ++sy)
                    for (int sx = 0; sx < 5; ++sx)
                        frame[(top + y*height + sy)*W + 64 + x*5 + sx] = glyphs[y*48+x];
    text(64, compact ? 96 : 170, "DREAMCAST EVOLVED", rgb(160, 205, 235));
}

static void bar(int x, int y, int width, int height, uint16_t color) {
    for (int row = y; row < y + height; ++row)
        for (int col = x; col < x + width; ++col)
            frame[row * W + col] = color;
}

static void item(int y, const char *label, int selected, uint64_t now) {
    if (selected) {
        unsigned glow = (now / 8) % 100;
        if (glow > 50) glow = 100 - glow;
        bar(52, y - 3, 440, 31, rgb(15, 38 + glow / 4, 62 + glow / 3));
        bar(52, y - 3, 3, 31, rgb(120, 205, 245));
    }
    text(68, y, label, selected ? rgb(235, 248, 255) : rgb(140, 175, 195));
}

static void draw_menu(const menu_t *m, int controller, uint64_t now) {
    uint16_t white = rgb(220, 235, 245), dim = rgb(130, 165, 190);
    if (scene_ready()) memset(frame,0,sizeof(frame));
    else memcpy(frame,backdrop,sizeof(backdrop));
    if (m->page != PAGE_TITLE) {
        /* Dim the background under the menu, preserving the ring at right. */
        for (int y = 136; y < 400; ++y)
            for (int x = 44; x < 510; ++x)
                frame[y * W + x] = 0xa001;
    }
    title(m->page != PAGE_TITLE);
    const char *hint = "A / START: SELECT   B: BACK";
    if (m->page == PAGE_TITLE) {
        unsigned pulse = (now / 8) % 160;
        if (pulse > 80) pulse = 160 - pulse;
        text(64, 300, "PRESS START", rgb(150 + pulse, 170 + pulse, 175 + pulse));
        hint = "HALO: DREAMCAST EVOLVED";
    } else if (m->page == PAGE_MAIN) {
        text(64, 145, "MAIN MENU", dim);
        static const char *labels[] = {"CAMPAIGN", "SETTINGS", "CONTROLS", "CREDITS"};
        for (int i = 0; i < 4; ++i) item(192 + i * 38, labels[i], i == m->main_row, now);
        static const char *descriptions[] = {
            "A10 level viewer (preview).", "Adjust music and menu sounds.",
            "Dreamcast controller guide.", "The people behind Halo."
        };
        text(64, 356, descriptions[m->main_row], dim);
    } else if (m->page == PAGE_SETTINGS) {
        char volume[32];
        snprintf(volume, sizeof(volume), "MUSIC VOLUME   < %3d%% >", m->music_volume * 10);
        text(64, 145, "AUDIO SETTINGS", dim);
        item(192, m->music_enabled ? "MUSIC             ON" : "MUSIC             OFF", m->settings_row == 0, now);
        item(230, volume, m->settings_row == 1, now);
        item(268, m->effects_enabled ? "MENU SOUNDS       ON" : "MENU SOUNDS       OFF", m->settings_row == 2, now);
        item(306, "RESTORE DEFAULTS", m->settings_row == 3, now);
        text(64, 356, "Settings last until reset.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_CAMPAIGN) {
        text(64, 145, "CAMPAIGN", dim);
        text(64, 208, "PILLAR OF AUTUMN", white);
        /* bfont cells are 12 px wide; keep every line under 36 characters so it stays inside the panel */
        text(64, 240, "Level viewer preview, not a game.", dim);
        text(64, 268, "STICK move  DPAD look  L run", dim);
        text(64, 292, "A/B up/down  X light  Y walk", dim);
        text(64, 316, "R+DPAD up/down: brightness", dim);
        text(64, 340, "R+DPAD left: stats  R+A: sound", dim);
        text(64, 372, "A: ENTER   B: MAIN MENU", white);
    } else if (m->page == PAGE_CONTROLS) {
        text(64, 145, "CONTROLS", dim);
        text(64, 200, "D-PAD / STICK   Navigate", white);
        text(64, 238, "A / START      Select", white);
        text(64, 276, "B              Back", white);
        text(64, 314, "LEFT / RIGHT   Adjust settings", white);
        text(64, 360, "Hold direction to repeat.", dim);
    } else {
        text(64, 145, "CREDITS", dim);
        text(64, 192, "HALO: COMBAT EVOLVED", white);
        text(64, 224, "Bungie / Microsoft", dim);
        text(64, 266, "Original music", white);
        text(64, 298, "Martin O'Donnell", dim);
        text(64, 326, "Michael Salvatori", dim);
        text(64, 368, "Dreamcast homebrew / KallistiOS", dim);
    }
    bar(64, 404, 512, 1, rgb(55, 95, 125));
    text(64, 416, controller ? hint : "CONNECT DREAMCAST CONTROLLER", dim);
    if (!audio_music_ready()) text(64, 448, "Music unavailable", dim);
    else if (!m->music_enabled || !m->music_volume) text(64, 448, "Music muted", dim);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    pvr_init_defaults();
#ifndef HALO_SKIP_INTRO
    intro_play();   /* A10 intro movie, START skips; silently absent without the a10 assets */
#endif
    bfont_set_encoding(BFONT_CODE_ISO8859_1);
    background();
    menu_t menu;
    menu_init(&menu);
    if (scene_init()<0) return 1;
    audio_init();
#ifdef HALO_AUTOSTART_LEVEL   /* test builds: make EXTRA_CFLAGS=-DHALO_AUTOSTART_LEVEL=\"a10a\" boots straight into the viewer */
    scene_shutdown();
    level_view(HALO_AUTOSTART_LEVEL);
    scene_init();
#endif
    for (;;) {
        maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *state = pad ? maple_dev_status(pad) : NULL;
        unsigned input = 0;
        if (state) {
            if ((state->buttons & CONT_DPAD_UP) || state->joyy < -48) input |= INPUT_UP;
            if ((state->buttons & CONT_DPAD_DOWN) || state->joyy > 48) input |= INPUT_DOWN;
            if ((state->buttons & CONT_DPAD_LEFT) || state->joyx < -48) input |= INPUT_LEFT;
            if ((state->buttons & CONT_DPAD_RIGHT) || state->joyx > 48) input |= INPUT_RIGHT;
            if (state->buttons & (CONT_START|CONT_A)) input |= INPUT_ACCEPT;
            if (state->buttons & CONT_B) input |= INPUT_BACK;
        }
        uint64_t now = timer_ms_gettime64();
        menu_sound_t event = menu_update(&menu, input, now);
        audio_update(&menu, event);
        draw_menu(&menu, state != NULL, now);
        scene_render(frame,menu.page!=PAGE_TITLE,now);
        if (menu.launch_level) {
            menu.launch_level=0;
            scene_shutdown();
            level_view("a10a");
            scene_init();
        }
    }
}
