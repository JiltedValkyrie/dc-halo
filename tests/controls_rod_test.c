/* tests/controls_rod_test: #351 controls_rod_filter (src/controls.h). A fake cont_cond as controls_dc.c reads it: a fishing rod at rest has ltrig (accel Z) 128, rtrig (reel) 0, joy2x / joy2y
 * (accel X / Y) wherever the rod hangs, plus its thumb stick and buttons. As a plain pad that holds L and drifts the look; the filter leaves the thumb stick and the buttons and nothing else. */
#include <stdio.h>
#include <string.h>
#include "controls.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "controls_rod_test failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

/* the pad block of controls_dc.c controls_dc_poll, on a fake raw condition (the mapping lines, copied): what a rod would have produced before the filter */
typedef struct { uint16_t buttons; uint8_t rtrig, ltrig, joyx, joyy, joy2x, joy2y; } fake_cond_t;
static void as_pad(controls_input_t *in, const fake_cond_t *c, unsigned face_pad_bits) {
    memset(in, 0, sizeof(*in));
    in->have_pad = 1;
    in->pad = face_pad_bits;
    in->ltrig = c->ltrig; in->rtrig = c->rtrig;
    if (c->ltrig > 64) in->pad |= 1u << PAD_L;
    if (c->rtrig > 64) in->pad |= 1u << PAD_R;
    in->lx = (int8_t)((int)c->joyx - 128); in->ly = (int8_t)((int)c->joyy - 128); in->rx = (int8_t)((int)c->joy2x - 128); in->ry = (int8_t)((int)c->joy2y - 128);
    in->rx_rest = in->rx; in->ry_rest = in->ry; in->second_stick = 1;   /* controls_stick2_poll saw an accel axis move */
    in->start = (c->buttons & 8u) != 0;
}

int main(void) {
    const unsigned faces = (1u << PAD_A) | (1u << PAD_X);
    const fake_cond_t rod = { 8u, 0, 128, 200, 60, 160, 90 };   /* START, the reel at rest, accel Z 128, the thumb stick right and up, the rod tilted */
    controls_input_t in;

    as_pad(&in, &rod, faces);
    CHECK(in.pad & (1u << PAD_L));            /* the bug: as a plain pad the rod holds L */
    CHECK(in.rx != 0 || in.ry != 0);          /* and drifts the look */
    CHECK(in.second_stick == 1);

    controls_rod_filter(&in);
    CHECK(!(in.pad & (1u << PAD_L)) && !(in.pad & (1u << PAD_R)));   /* no trigger buttons */
    CHECK(in.ltrig == 0 && in.rtrig == 0);                           /* the analogue triggers read 0 (a rest value of 128 is not a trigger) */
    CHECK(in.rx == 0 && in.ry == 0 && in.rx_rest == 0 && in.ry_rest == 0 && in.second_stick == 0);   /* no second stick */
    CHECK(in.lx == 72 && in.ly == -68);                              /* the thumb stick kept (joyx 200 - 128, joyy 60 - 128) */
    CHECK((in.pad & (1u << PAD_A)) && (in.pad & (1u << PAD_X)));     /* the face buttons kept */
    CHECK(in.start == 1 && in.have_pad == 1);                        /* START and the pad itself kept */

    /* the thumb stick raises the d-pad bits too (spec 1.4): a rod must not press them */
    as_pad(&in, &rod, faces | (1u << PAD_DUP) | (1u << PAD_DLEFT));
    controls_rod_filter(&in);
    CHECK(!(in.pad & ((1u << PAD_DUP) | (1u << PAD_DDOWN) | (1u << PAD_DLEFT) | (1u << PAD_DRIGHT))));
    CHECK((in.pad & (1u << PAD_A)) && (in.pad & (1u << PAD_X)));   /* the face buttons stay */

    /* the reel turning (rtrig up) must not fire R either */
    fake_cond_t turning = rod; turning.rtrig = 200;
    as_pad(&in, &turning, faces);
    CHECK(in.pad & (1u << PAD_R));
    controls_rod_filter(&in);
    CHECK(!(in.pad & (1u << PAD_R)) && in.rtrig == 0);

    /* the device decision as controls_dc.c makes it: the filter runs only when the NAME says rod. The capability word is the SAME 0xFE063F00 for the rod and for any dual-analog pad (Sega's
     * spec 00 3F 06 FE = KOS CONT_TYPE_DUAL_ANALOG_CONTROLLER = CONT_TYPE_FISHING_ROD): it decides nothing. */
    const unsigned WORD_DUAL = 0xFE063F00u, WORD_OTHER = 0xFE0600FEu;
    const unsigned ROD = WORD_DUAL, PAD = WORD_OTHER;   /* the log test below only needs two different words */
    typedef struct { unsigned word; const char *name; } fake_dev_t;
    const fake_dev_t dual_pad = { WORD_DUAL, " Dual Analog Controller   " }, real_rod = { WORD_DUAL, " Dreamcast Fishing Controller " }, other_word_rod = { WORD_OTHER, " Dreamcast Fishing Controller " };
    const fake_cond_t stick2 = { 8u, 90, 200, 150, 100, 30, 220 };   /* a dual-analog pad: both triggers pressed, both sticks moved */
    const unsigned dpad = (1u << PAD_DUP) | (1u << PAD_DLEFT);
    {   /* (a) a dual-analog pad whose name is NOT a rod: triggers and second stick untouched, d-pad untouched */
        as_pad(&in, &stick2, faces | dpad);
        const controls_input_t before = in;
        if (controls_rod_name(dual_pad.name, 30)) controls_rod_filter(&in);
        CHECK(!memcmp(&before, &in, sizeof(in)));
        CHECK((in.pad & (1u << PAD_L)) && (in.pad & (1u << PAD_R)) && in.ltrig == 200 && in.rtrig == 90 && in.second_stick == 1 && (in.pad & dpad) == dpad);
    }
    {   /* (b) the rod (its word AND its name): the accelerometer and reel zeroed, the d-pad bits cleared, the thumb stick and the buttons kept */
        as_pad(&in, &rod, faces | dpad);
        if (controls_rod_name(real_rod.name, 30)) controls_rod_filter(&in);
        CHECK(in.ltrig == 0 && in.rtrig == 0 && !(in.pad & ((1u << PAD_L) | (1u << PAD_R))) && in.rx == 0 && in.ry == 0 && in.second_stick == 0);
        CHECK(!(in.pad & dpad));
        CHECK(in.lx == 72 && in.ly == -68 && (in.pad & (1u << PAD_A)) && (in.pad & (1u << PAD_X)) && in.start == 1);
    }
    {   /* (c) a rod that reports ANOTHER word, with the name: still a rod */
        as_pad(&in, &rod, faces | dpad);
        if (controls_rod_name(other_word_rod.name, 30)) controls_rod_filter(&in);
        CHECK(in.ltrig == 0 && !(in.pad & (1u << PAD_L)) && !(in.pad & dpad) && in.lx == 72 && in.ly == -68);
    }

    /* detection by NAME only (Sega's spec: " Dreamcast Fishing Controller ", 30 B space padded; the capability word 0xFE063F00 is any dual-analog pad's) */
    CHECK(controls_rod_name(" Dreamcast Fishing Controller ", 30));   /* the product name exactly as Sega's spec gives it */
    CHECK(controls_rod_name("FISHING CONTROLLER", 30) && controls_rod_name("tsuri fish rod", 30));   /* any case, anywhere in the name */
    CHECK(!controls_rod_name("Dreamcast Controller", 30) && !controls_rod_name(" Dual Analog Controller    ", 30));   /* a pad with the SAME word as the rod (dual analog) is not a rod */
    CHECK(!controls_rod_name("Interact Fission", 30) && !controls_rod_name("", 30) && !controls_rod_name(NULL, 30));
    /* the name field is 30 bytes and not NUL-terminated: nothing is read past its size */
    CHECK(controls_rod_name("xxxxxxxxxxxxxxxxxxxxxxxxxxFISH", 30) == 1 && controls_rod_name("xxxxxxxxxxxxxxxxxxxxxxxxxxFISH", 29) == 0);   /* 26..29: cut at 29 bytes, no match */
    /* the once-per-device log */
    {
        controls_padlog_t log; memset(&log, 0, sizeof(log));
        int a, b;
        CHECK(controls_padlog_due(&log, &a, ROD) == 1);                            /* first sight */
        CHECK(controls_padlog_due(&log, &a, ROD) == 0 && controls_padlog_due(&log, &a, ROD) == 0);   /* the same device: silent */
        CHECK(controls_padlog_due(&log, &b, PAD) == 1);                            /* another device */
        CHECK(controls_padlog_due(&log, &a, PAD) == 1);                            /* the same pointer, another word: logged */
        unsigned printed = 3;
        for (unsigned i = 0; i < 40; i++) printed += (unsigned)controls_padlog_due(&log, (i & 1) ? &a : &b, ROD + i);   /* a device that keeps changing: capped */
        CHECK(printed == 8);
    }
    {   /* #506: the rod on any port, the pad (VMU) beside it in either order; the 30-byte maple names, space padded (size 30 passed: the NUL is past it) */
        static const char rodn[31] = " Dreamcast Fishing Controller ", padn[31] = "Dreamcast Controller          ";
        const char *a_rod[4] = { rodn, padn, NULL, NULL }, *a_pad[4] = { padn, rodn, NULL, NULL }, *d_rod[4] = { padn, NULL, NULL, rodn };
        const char *no_rod[4] = { NULL, padn, padn, NULL }, *rod_only[4] = { NULL, NULL, rodn, NULL }, *none[4] = { NULL, NULL, NULL, NULL };
        CHECK(controls_rod_port(a_rod, 30) == 0 && controls_pad_port(a_rod, 0) == 1);     /* rod A, pad B */
        CHECK(controls_rod_port(a_pad, 30) == 1 && controls_pad_port(a_pad, 1) == 0);     /* pad A, rod B: the case the first controller missed */
        CHECK(controls_rod_port(d_rod, 30) == 3 && controls_pad_port(d_rod, 3) == 0);     /* pad A, rod D */
        CHECK(controls_rod_port(no_rod, 30) == -1 && controls_pad_port(no_rod, -1) == 1); /* no rod: the first controller, as with the setting off */
        CHECK(controls_rod_port(rod_only, 30) == 2 && controls_pad_port(rod_only, 2) == -1);
        CHECK(controls_rod_port(none, 30) == -1 && controls_pad_port(none, -1) == -1);
    }
    printf("controls_rod_test: ok\n");
    return 0;
}
