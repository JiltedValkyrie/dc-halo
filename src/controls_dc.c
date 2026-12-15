#include <kos.h>
#include <sh4zam/shz_sh4zam.h>
#include <dc/maple/keyboard.h>
#include <dc/maple/mouse.h>
#include <dc/vblank.h>
#include <stdlib.h>
#include <string.h>
#include "controls_dc.h"
#include "menu.h"
#include "serial_out.h"
#include "dce_mem.h"

static void set_key(controls_input_t *in, unsigned usage) { in->keys[usage >> 3] |= (uint8_t)(1u << (usage & 7)); }

/* #347: KOS overwrites the mouse's dx / dy / dz at every Maple reply (mouse.c:57-62, one poll a VBL, maple_irq.c:228-245), so a frame at 30 fps that reads the status once sees every second
 * movement and wheel notch lost. A VBL handler (vblank.h) adds them up; controls_dc_poll takes the sums once per VBL (two polls in one frame, the gallery's, see the same movement). A reply
 * that was late is read twice (a stale dx counted again): the wheel's one switch per scroll (controls_wheel_step) and a movement of 1 pixel make it harmless. */
static struct { int dx, dy, dz; uint8_t buttons; uint32_t seq; } mouse_acc;   /* written by the handler (IRQ), read with interrupts off */
static struct { float dx, dy; int wheel; uint8_t buttons; uint32_t seen; controls_wheel_t step; } mouse_taken;
static int mouse_hooked;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
controls_mouse_tally_t controls_mouse_tally;
static int menu_poll;   /* 1 while controls_dc_menu_input polls */
#endif

#if SERIAL_VERBOSE
/* #536 MOUSE diagnostic (a PARITYTEST image only; SERIAL LOG FULL sends it): how many VBLs each take of the mouse sums. A frame of 2 VBLs now and 3 the next moves the view 1 : 1.5 at one hand speed. A take
 * is one controls_dc_poll that found a new VBL; win[] counts takes of 1, 2, 3 and 4 or more VBLs. Main thread only (mouse_take), no IRQ access. */
static struct { unsigned win[4]; int max_dx; long sum_dx, sum_dy; uint64_t next_ms; } mouse_diag;

/* Raw mouse burst: once the mouse has been still for MOUSE_BURST_STILL_VBLS, the next
 * MOUSE_BURST_VBLS replies are kept, raw reply words and cooked movement, and printed once
 * a boot. Shows which reply word carries the up / down movement. */
#define MOUSE_BURST_VBLS 64
#define MOUSE_BURST_STILL_VBLS 60
#define MOUSE_BURST_WORDS 6

enum {
    MOUSE_BURST_WAIT,
    MOUSE_BURST_TAKING,
    MOUSE_BURST_FULL,
    MOUSE_BURST_PRINTED
};

typedef struct {
    uint32_t word[MOUSE_BURST_WORDS];
    int16_t dx;
    int16_t dy;
} mouse_burst_row_t;

static mouse_burst_row_t mouse_burst[MOUSE_BURST_VBLS] __attribute__((aligned(32)));
static unsigned mouse_burst_count;
static unsigned mouse_burst_still;
static volatile int mouse_burst_state;   /* written by the VBL handler, read by the poll */

/* Waits for a still second, then starts on the first movement. VBL handler only. */
static int mouse_burst_armed(const mouse_state_t *ms) {
    if (mouse_burst_state != MOUSE_BURST_WAIT)
        return mouse_burst_state == MOUSE_BURST_TAKING;
    const int moved = ms->dx != 0 || ms->dy != 0;
    if (!moved) {
        mouse_burst_still++;
        return 0;
    }
    if (mouse_burst_still < MOUSE_BURST_STILL_VBLS) {
        mouse_burst_still = 0;
        return 0;
    }
    mouse_burst_state = MOUSE_BURST_TAKING;
    return 1;
}

/* Keeps one row a VBL: the reply's first words (header, function, buttons, axes) and the
 * movement KOS cooked from them. VBL handler only. */
static void mouse_burst_vbl(const maple_device_t *md, const mouse_state_t *ms) {
    if (!mouse_burst_armed(ms))
        return;
    mouse_burst_row_t *row = &mouse_burst[mouse_burst_count];
    shz_memcpy4(row->word, md->frame.recv_buf, sizeof(row->word));
    row->dx = (int16_t)ms->dx;
    row->dy = (int16_t)ms->dy;
    mouse_burst_count++;
    if (mouse_burst_count == MOUSE_BURST_VBLS)
        mouse_burst_state = MOUSE_BURST_FULL;
}
#endif

static void mouse_vbl(uint32_t code, void *data) {
    (void)code; (void)data;
    maple_device_t *md = maple_enum_type(0, MAPLE_FUNC_MOUSE);
    const mouse_state_t *ms = md ? (const mouse_state_t *)maple_dev_status(md) : NULL;
    if (ms) {
        mouse_acc.dx += ms->dx; mouse_acc.dy += ms->dy; mouse_acc.dz += ms->dz;
        mouse_acc.buttons |= (uint8_t)ms->buttons;
#if SERIAL_VERBOSE
        mouse_burst_vbl(md, ms);
#endif
    } else
        mouse_acc.dx = mouse_acc.dy = mouse_acc.dz = mouse_acc.buttons = 0;   /* unplugged: no stale movement when it comes back */
    mouse_acc.seq++;
}

/* What the mouse did since the last VBL taken: the movement and wheel are summed, a button is down if it was at any VBL of the interval. */
static void mouse_take(controls_input_t *in, float dt) {
    if (!mouse_hooked) { mouse_hooked = 1; vblank_handler_add(mouse_vbl, NULL); }
    const irq_mask_t old = irq_disable();
    if (mouse_acc.seq != mouse_taken.seen) {
        const int dx = mouse_acc.dx, dy = mouse_acc.dy, dz = mouse_acc.dz;
        const uint8_t buttons = mouse_acc.buttons;
#if SERIAL_VERBOSE
        {   const uint32_t vbls = mouse_acc.seq - mouse_taken.seen;
            mouse_diag.win[vbls >= 4 ? 3 : vbls ? vbls - 1 : 0]++;
            mouse_diag.sum_dx += dx; mouse_diag.sum_dy += dy;
            if (abs(dx) > mouse_diag.max_dx) mouse_diag.max_dx = abs(dx);
        }
#endif
        mouse_taken.seen = mouse_acc.seq;
        mouse_acc.dx = mouse_acc.dy = mouse_acc.dz = 0;
        mouse_acc.buttons = 0;
        irq_restore(old);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        {   controls_mouse_tally_t *t = &controls_mouse_tally;
            t->takes++; t->abs_dx += abs(dx); t->abs_dy += abs(dy);
            if (abs(dx) > t->max_dx) t->max_dx = abs(dx);
            if (menu_poll) { t->menu_takes++; t->menu_abs_dx += abs(dx); }
        }
#endif
        mouse_taken.dx = (float)dx; mouse_taken.dy = (float)dy;
        mouse_taken.wheel = controls_wheel_step(&mouse_taken.step, -dz, dt);   /* the Maple mouse reports a scroll toward the user as positive */
        mouse_taken.buttons = 0;
        if (buttons & MOUSE_LEFTBUTTON) mouse_taken.buttons |= 1u << MOUSE_BTN_LEFT;
        if (buttons & MOUSE_MIDDLEBUTTON) mouse_taken.buttons |= 1u << MOUSE_BTN_MIDDLE;
        if (buttons & MOUSE_RIGHTBUTTON) mouse_taken.buttons |= 1u << MOUSE_BTN_RIGHT;
        if (buttons & MOUSE_SIDEBUTTON) mouse_taken.buttons |= 1u << MOUSE_BTN_SIDE;
    } else
        irq_restore(old);
    in->mouse_buttons = mouse_taken.buttons;
    in->mouse_dx = mouse_taken.dx;
    in->mouse_dy = mouse_taken.dy;
    in->wheel = mouse_taken.wheel;
}

/* FISHING ROD (EXP) serial readout: at most once a second, only after a value moved more than 4 counts; QUIET images leave the row out (serial_tier.h "ROD: "), FULL sends it. */
static void rod_readout(const controls_input_t *in, const maple_device_t *pad, float dt) {
    static int last[6];
    static float wait;
    const int now[6] = { in->rod_raw[0], in->rod_raw[1], in->rod_raw[2], in->rod_reel, in->lx, in->ly };
    if ((wait -= dt) > 0.0f) return;
    int moved = 0;
    for (int i = 0; i < 6; i++) if (abs(now[i] - last[i]) > 4) moved = 1;
    if (!moved) return;
    dce_memcpy(last, now, sizeof(last));
    wait = 1.0f;
    printf("ROD: type %08lx name '%.30s' z %d x %d y %d reel %d stick %d,%d\n", (unsigned long)pad->info.function_data[0], pad->info.product_name,
           now[2], now[0], now[1], now[3], now[4], now[5]);
}

/* #442 CONTROLLERS (SETTINGS > DEBUG > CONTROLLERS, dev images): what Maple answered on the four ports, live. KOS: maple_enum_dev (port, unit 0 = the main device, 1..5 the sub-devices) and
 * maple_dev_status, both plain reads of what the Maple DMA already brought (no bus traffic, no allocation); polled once a frame, only on a dev image. The product name is 30 bytes, not NUL terminated. */
static void ctl_probe_fill(void) {
    for (int p = 0; p < 4; p++) {
        menu_ctl_port_t *c = &menu_ctl_port[p];
        dce_memset(c, 0, sizeof(*c));
        maple_device_t *d = maple_enum_dev(p, 0);
        if (!d) continue;
        c->present = 1;
        c->functions = (uint32_t)d->info.functions;
        c->caps = (uint32_t)d->info.function_data[0];
        for (int i = 0; i < 30; i++) {
            const char ch = d->info.product_name[i];
            c->name[i] = ch >= 32 && ch < 127 ? ch : ' ';
        }
        for (int i = 29; i >= 0 && c->name[i] == ' '; i--) c->name[i] = 0;
        if (d->info.functions & MAPLE_FUNC_CONTROLLER) {
            const cont_state_t *s = (const cont_state_t *)maple_dev_status(d);
            if (s) {
                c->controller = 1;
                c->buttons = (uint32_t)s->buttons;
                c->jx = (int8_t)s->joyx; c->jy = (int8_t)s->joyy; c->j2x = (int8_t)s->joy2x; c->j2y = (int8_t)s->joy2y;
                c->lt = (uint8_t)s->ltrig; c->rt = (uint8_t)s->rtrig;
            }
        }
        for (int u = 1; u <= 5; u++) {
            maple_device_t *sub = maple_enum_dev(p, u);
            c->subf[u - 1] = sub ? (uint32_t)sub->info.functions : 0u;
        }
    }
}

/* #506 FISHING ROD (EXP) on any port: with the setting on, a rod on any port plays and the pad (always there too: the rod has no VMU slot) keeps START, the menus and the raw debug
 * reads; off, or no rod: the first controller as before. Rod alone (no other pad): both are the rod (it has START). KOS maple_enum_dev (port, unit 0): a plain read of what the Maple
 * DMA already brought. want_pad 0: the device that plays, 1: the pad beside it. */
static maple_device_t *pick(int want_pad) {
    if (controls_rod_mode) {
        maple_device_t *dev[4]; const char *names[4];
        for (int p = 0; p < 4; p++) {
            dev[p] = maple_enum_dev(p, 0);
            names[p] = dev[p] && (dev[p]->info.functions & MAPLE_FUNC_CONTROLLER) ? dev[p]->info.product_name : NULL;
        }
        static int last = -1;
        static unsigned logs;
        const int r = controls_rod_port(names, (unsigned)sizeof(dev[0]->info.product_name));
        if (r >= 0) {
            const int q = controls_pad_port(names, r);
            if (r != last && logs < 8) { logs++; printf("CONTROLS: fishing rod on port %c plays, pad on port %c\n", 'A' + r, q >= 0 ? 'A' + q : '-'); }   /* a port change (hot-plug), 8 rows a boot */
            last = r;
            return dev[want_pad && q >= 0 ? q : r];
        }
        last = -1;
    }
    return maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
}
maple_device_t *controls_dc_player_pad(void) { return pick(0); }
maple_device_t *controls_dc_pad(void) { return pick(1); }

/* The pad's buttons and the triggers past 64 as PAD_ bits (controls_dc_poll, and the pad beside the rod in the menus). */
static unsigned pad_bits(const cont_state_t *s) {
    static const struct { uint16_t cont; uint8_t pad; } map[] = {   /* CONT_ bits 1..10 fit 16 bits: 32 B, not 64 */
        { CONT_A, PAD_A }, { CONT_B, PAD_B }, { CONT_X, PAD_X }, { CONT_Y, PAD_Y },
        { CONT_DPAD_UP, PAD_DUP }, { CONT_DPAD_DOWN, PAD_DDOWN }, { CONT_DPAD_LEFT, PAD_DLEFT }, { CONT_DPAD_RIGHT, PAD_DRIGHT },
    };
    unsigned bits = 0;
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (s->buttons & map[i].cont) bits |= 1u << map[i].pad;
    if (s->ltrig > 64) bits |= 1u << PAD_L;
    if (s->rtrig > 64) bits |= 1u << PAD_R;
    return bits;
}

static cont_state_t *aux_state;   /* #506: the pad beside the rod, this poll (NULL: none, or the setting off) */

/* Which device plays the menus: the keyboard once a key is down with no pad button or stick pushed, the pad once the reverse; both at once or neither leave it as it was. A keyboard with no pad is
 * the only choice, no keyboard means the pad. The menus read it (menu_draw_info_t.keys) to name the keys or the buttons, whatever the control scheme. */
static int keys_in_use;
static void keys_track(const controls_input_t *in, const cont_state_t *s) {
    int key_down = 0, pad_down = 0;
    for (unsigned i = 0; i < sizeof(in->keys); i++) key_down |= in->keys[i] != 0;
    if (s) pad_down = in->pad != 0 || (s->buttons & CONT_START) || abs(in->lx) > 64 || abs(in->ly) > 64;
    if (!in->have_keyboard) keys_in_use = 0;
    else if (!in->have_pad) keys_in_use = 1;
    else if (key_down && !pad_down) keys_in_use = 1;
    else if (pad_down && !key_down) keys_in_use = 0;
}
int controls_dc_keys_in_use(void) { return keys_in_use; }

#if SERIAL_VERBOSE
/* The MOUSE row: at most once a second, only after the mouse moved, only at SERIAL LOG FULL (the serial's 87 us a byte: about 9 ms in the frame that prints it). */
static void mouse_diag_row(void) {
    const uint64_t now = timer_ms_gettime64();
    if (now < mouse_diag.next_ms) return;
    mouse_diag.next_ms = now + 1000;
    const int moved = mouse_diag.sum_dx || mouse_diag.sum_dy || mouse_diag.max_dx;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    static unsigned rows;   /* #571: a test image's default log level (ERRORS) sends it too, 30 rows a boot */
    if (moved && serial_out_tier() >= SERIAL_ERRORS && rows < 30 && ++rows)
#else
    if (moved && serial_out_tier() >= SERIAL_FULL)
#endif
        printf("MOUSE: takes of 1 / 2 / 3 / 4+ VBLs %u / %u / %u / %u, largest dx %d, raw sums dx %ld dy %ld\n", mouse_diag.win[0], mouse_diag.win[1], mouse_diag.win[2], mouse_diag.win[3],
               mouse_diag.max_dx, mouse_diag.sum_dx, mouse_diag.sum_dy);
    dce_memset(&mouse_diag.win, 0, sizeof(mouse_diag.win));
    mouse_diag.max_dx = 0; mouse_diag.sum_dx = mouse_diag.sum_dy = 0;
}

/* Prints the raw mouse burst once, when it is full: one row per VBL. */
static void mouse_burst_print(void) {
    if (mouse_burst_state != MOUSE_BURST_FULL)
        return;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const int tier = SERIAL_ERRORS;
#else
    const int tier = SERIAL_FULL;
#endif
    if (serial_out_tier() < tier)
        return;
    mouse_burst_state = MOUSE_BURST_PRINTED;
    printf("MOUSE RAW: %u VBLs after a still second: reply words 0-5, cooked dx dy"
           " (printed once; about 0.5 s serial stall, expected)\n",
           (unsigned)MOUSE_BURST_VBLS);
    for (unsigned i = 0; i < MOUSE_BURST_VBLS; i++) {
        const mouse_burst_row_t *r = &mouse_burst[i];
        printf("MOUSE RAW %2u: %08lx %08lx %08lx %08lx %08lx %08lx dx %d dy %d\n", i,
               (unsigned long)r->word[0], (unsigned long)r->word[1],
               (unsigned long)r->word[2], (unsigned long)r->word[3],
               (unsigned long)r->word[4], (unsigned long)r->word[5], r->dx, r->dy);
    }
}
#endif

void controls_dc_poll(controls_input_t *in, float dt) {
    dce_memset(in, 0, sizeof(*in));
    if (menu_dev_image) ctl_probe_fill();   /* #442 */
    maple_device_t *pad = controls_dc_player_pad();
    cont_state_t *s = pad ? maple_dev_status(pad) : NULL;
    static controls_stick2_t st2;   /* another pad, other capability bits or a poll with no pad in between: its own rest (controls_stick2_poll) */
    if (!s) controls_stick2_absent(&st2);
    if (s) {
        in->have_pad = 1;
        in->pad = pad_bits(s);
        in->ltrig = (uint8_t)s->ltrig; in->rtrig = (uint8_t)s->rtrig;
        in->lx = (int8_t)s->joyx; in->ly = (int8_t)s->joyy; in->rx = (int8_t)s->joy2x; in->ry = (int8_t)s->joy2y;
        {   /* a second stick: the capability bits (KOS cont_has_capabilities; a plain pad reports the first stick and the triggers only) or an axis seen to move from where it first rested
             * (an emulator may report an unused axis at a fixed raw 0, which KOS turns into -128: that is not a stick). Once seen, it stays. */
            const unsigned caps = (unsigned)pad->info.function_data[0];   /* the capability bits (KOS controller.c CONT_FUNCTION_DATA_INDEX 0) */
            const int seen = controls_stick2_poll(&st2, pad, caps, in->rx, in->ry, &in->rx_rest, &in->ry_rest);
            in->second_stick = controls_second_stick_decide(controls_second_stick_mode, caps, seen);   /* #442: a word that claims every bit is not believed */
            menu_ctl_trusted = controls_caps_trusted(caps); menu_ctl_seen = seen != 0; menu_ctl_second = in->second_stick;   /* the CONTROLLERS tab's verdict */
        }
        {   /* the capability word and the maple name, once per device: a rod that reports another word is added from this line */
            static controls_padlog_t plog;
            const unsigned word = (unsigned)pad->info.function_data[0];
            if (controls_padlog_due(&plog, pad, word)) printf("CONTROLS: pad type %08lx '%.30s'\n", (unsigned long)word, pad->info.product_name);
        }
        static controls_rod_t rod;
        if (controls_rod_name(pad->info.product_name, (unsigned)sizeof(pad->info.product_name))) {   /* #351: its accelerometer and reel ride the trigger / second-stick channels: not a trigger or a stick; the NAME says rod (the capability word is a dual-analog pad's too) */
            static int logged;
            in->have_rod = 1;   /* FISHING ROD (EXP): the layer's own values, read before the filter zeroes the channels */
            in->rod_raw[0] = (int8_t)s->joy2x; in->rod_raw[1] = (int8_t)s->joy2y; in->rod_raw[2] = (int8_t)(s->ltrig - 128);
            in->rod_reel = (uint8_t)s->rtrig;
            controls_rod_step(&rod, in, dt);
            rod_readout(in, pad, dt);
            controls_rod_filter(in);
            if (!logged) { logged = 1; printf("CONTROLS: fishing rod: accelerometer and reel ignored unless FISHING ROD (EXP) is on\n"); }
        } else
            controls_rod_reset(&rod);   /* a rod plugged in again starts from its reading and levels again */
        menu_rod_seen = in->have_rod;
        if (in->have_rod) {
            for (int i = 0; i < 3; i++) menu_rod_raw[i] = in->rod_raw[i], menu_rod_g[i] = in->rod_g[i];
            menu_rod_raw[3] = in->rod_reel;
            menu_rod_word = (unsigned)pad->info.function_data[0];
            menu_rod_readout = (s->buttons & CONT_X) != 0;   /* X held on the FISHING ROD row: the raw axes on the note line (menu_draw.c) */
        }
        if (s->buttons & CONT_START) in->start = 1;
    }
    aux_state = NULL;
    if (in->have_rod && controls_rod_mode) {   /* #506: the pad beside the rod: its START pauses; its stick and buttons do not play */
        maple_device_t *aux = controls_dc_pad();
        aux_state = aux && aux != pad ? maple_dev_status(aux) : NULL;   /* rod alone: aux is the rod, whose raw accel Z would hold L */
        if (aux_state && (aux_state->buttons & CONT_START)) in->start = 1;
    }
    maple_device_t *kd = maple_enum_type(0, MAPLE_FUNC_KEYBOARD);
    kbd_state_t *ks = kd ? kbd_get_state(kd) : NULL;
    if (ks) {
        in->have_keyboard = 1;
        for (unsigned k = 0x04; k <= 0x65; k++)
            if (ks->key_states[k].is_down) set_key(in, k);
        kbd_mods_t mods = ks->cond.modifiers;
        if (mods.lctrl) set_key(in, 0xe0);
        if (mods.lshift) set_key(in, 0xe1);
        if (mods.lalt) set_key(in, 0xe2);
        if (mods.rctrl) set_key(in, 0xe4);
        if (mods.rshift) set_key(in, 0xe5);
        if (mods.ralt) set_key(in, 0xe6);
        if (ks->key_states[KEY_ESCAPE].is_down) in->start = 1;
    }
    maple_device_t *md = maple_enum_type(0, MAPLE_FUNC_MOUSE);
    mouse_state_t *ms = md ? (mouse_state_t *)maple_dev_status(md) : NULL;
    if (ms) {
        in->have_mouse = 1;
        mouse_take(in, dt);
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    {   /* #571: which keyboard and mouse were found, once each time one comes or goes (8 rows a boot) */
        static const maple_device_t *said_k, *said_m;
        static unsigned rows;
        const maple_device_t *k = ks ? kd : NULL, *m = ms ? md : NULL;
        if ((k != said_k || m != said_m) && rows < 8) {
            rows++;
            printf("CONTROLS: keyboard %c%d, mouse %c%d\n", k ? 'A' + k->port : '-', k ? k->unit : 0, m ? 'A' + m->port : '-', m ? m->unit : 0);
        }
        said_k = k; said_m = m;
    }
#endif
    keys_track(in, s);
#if SERIAL_VERBOSE
    mouse_diag_row();
    mouse_burst_print();
#endif
}

unsigned controls_dc_menu_input(int *have_input) {
    controls_input_t in;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    menu_poll = 1;
    controls_dc_poll(&in, 1.0f / 60.0f);
    menu_poll = 0;
#else
    controls_dc_poll(&in, 1.0f / 60.0f);
#endif
    unsigned input = 0;
    if (have_input) *have_input = in.have_pad || in.have_keyboard;
    if (in.have_pad) {
        input |= menu_pad_input(&in);
    }
    if (in.have_pad) {   /* START as on the pad alone, unless the keyboard's escape is what is down */
        maple_device_t *pad = controls_dc_player_pad();
        cont_state_t *s = pad ? maple_dev_status(pad) : NULL;
        if (s && (s->buttons & CONT_START)) input |= INPUT_ACCEPT;
    }
    {   /* #506: the pad beside the rod drives the menus too (D-pad, stick, A, B, L, R, START) */
        const cont_state_t *as = aux_state;   /* the poll above found it */
        if (as) {
            controls_input_t pin;
            dce_memset(&pin, 0, sizeof(pin));
            pin.have_pad = 1; pin.pad = pad_bits(as);
            pin.lx = (int8_t)as->joyx; pin.ly = (int8_t)as->joyy;
            input |= menu_pad_input(&pin);
            if (as->buttons & CONT_START) input |= INPUT_ACCEPT;
        }
    }
    if (in.have_keyboard) input |= menu_key_input(&in);
    return input;
}

#define TYPED_KEY_MASK 0xffu
#define TYPED_BACKSPACE 8
/* One queued key as a menu character: its HID usage in the low byte (xlat off).
 * 0 for a key the name editor does not take. */
static char typed_char(unsigned key) {
    if (key >= KBD_KEY_A && key <= KBD_KEY_Z)
        return (char)('A' + (key - KBD_KEY_A));
    if (key >= KBD_KEY_1 && key <= KBD_KEY_9)
        return (char)('1' + (key - KBD_KEY_1));
    if (key == KBD_KEY_0)
        return '0';
    if (key == KBD_KEY_MINUS)
        return '-';
    return key == KBD_KEY_BACKSPACE ? (char)TYPED_BACKSPACE : 0;
}

int controls_dc_typed(char *out, int max) {
    maple_device_t *kd = maple_enum_type(0, MAPLE_FUNC_KEYBOARD);
    int n = 0;
    if (!kd)
        return 0;
    for (int k = kbd_queue_pop(kd, false); k != KBD_QUEUE_END; k = kbd_queue_pop(kd, false)) {
        const char c = typed_char((unsigned)k & TYPED_KEY_MASK);
        if (c && n < max)
            out[n++] = c;
    }
    return n;
}

static int capture_armed;   /* everything was released since the capture began */

void controls_dc_capture_begin(void) { capture_armed = 0; }

unsigned controls_dc_capture(void) {
    controls_input_t in;
    controls_dc_poll(&in, 1.0f / 60.0f);
    unsigned found = 0;
    /* pad START and the keyboard's escape cancel and clear; checked first so a held modifier cannot hide them */
    if (in.start) found = CONTROLS_CAPTURE_CLEAR;
    for (unsigned b = 0; !found && b <= PAD_R; b++)
        if ((in.pad >> b) & 1u) found = IN_PAD + b;
    if (!found) {   /* a stick pushed far, the second stick too */
        static const struct { unsigned negative, positive; } axes[] = {   /* lx ly rx ry: the first direction is the negative one */
            { PAD_LS_LEFT, PAD_LS_RIGHT }, { PAD_LS_UP, PAD_LS_DOWN }, { PAD_RS_LEFT, PAD_RS_RIGHT }, { PAD_RS_UP, PAD_RS_DOWN },
        };
        int vals[4] = { in.lx, in.ly, in.rx, in.ry };
        for (unsigned i = 0; !found && i < 4; i++) {
            if (vals[i] < -96) found = IN_PAD + axes[i].negative;
            else if (vals[i] > 96) found = IN_PAD + axes[i].positive;
        }
    }
    for (unsigned k = 0; !found && k < 256; k++)
        if ((in.keys[k >> 3] >> (k & 7)) & 1u) found = IN_KEY + k;
    for (unsigned b = 0; !found && b <= MOUSE_BTN_SIDE; b++)
        if ((in.mouse_buttons >> b) & 1u) found = IN_MOUSE + b;
    if (!found && in.wheel) found = IN_MOUSE + MOUSE_WHEEL_ANY;
    if (!found && in.have_mouse) {   /* a firm sweep binds the look direction */
        if (in.mouse_dx < -30.0f) found = IN_MOUSE + MOUSE_MOVE_LEFT;
        else if (in.mouse_dx > 30.0f) found = IN_MOUSE + MOUSE_MOVE_RIGHT;
        else if (in.mouse_dy < -30.0f) found = IN_MOUSE + MOUSE_MOVE_UP;
        else if (in.mouse_dy > 30.0f) found = IN_MOUSE + MOUSE_MOVE_DOWN;
    }
    if (!capture_armed) {   /* the press that opened the capture must be let go before the next one counts */
        if (!found) capture_armed = 1;
        return 0;
    }
    return found;
}

void controls_dc_service_capture(menu_t *m, unsigned *input) {
    static int was_capturing;
    if (!m->remap_capture) { was_capturing = 0; *input = menu_remap_settle(m, *input); return; }
    if (!was_capturing) { controls_dc_capture_begin(); was_capturing = 1; }
    unsigned got = controls_dc_capture();
    if (got) { menu_remap_apply(m, got); was_capturing = 0; }
    *input = 0;   /* the menu sees nothing while a binding is being captured */
}
