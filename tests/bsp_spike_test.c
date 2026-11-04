/* Host test for src/bsp_spike.h: the BSP phase's rest, the cause of a frame, the window's slowest frame, the last slow frame (50 ms or a CAMDIAG crossing),
 * the window reset and the view's lines. */
#include <stdio.h>
#include <string.h>
#include "bsp_spike.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static bs_frame_t frame(uint32_t bsp, uint32_t xf, uint32_t sub, uint32_t dst, uint32_t other_phase, uint32_t other_us) {
    bs_frame_t f;
    memset(&f, 0, sizeof(f));
    f.phase_us[PL_PHASE_BSP] = bsp;
    f.part_us[BS_XFORM] = xf; f.part_us[BS_SUBMIT] = sub; f.part_us[BS_DSTORE] = dst;
    f.phase_us[other_phase] += other_us;
    f.phase_us[PL_PHASE_VBLANK] += 1000;   /* idle: never the cause */
    for (unsigned i = 0; i < PL_PHASES; i++) f.frame_us += f.phase_us[i];
    bs_finish(&f);
    return f;
}

int main(void) {
    int failures = 0;
    /* the phases the lines name by index */
    CHECK(!strcmp(pl_phases[PL_PHASE_BSP].name, "World draw (BSP)") && !strcmp(pl_phases[PL_PHASE_VBLANK].name, "Vblank wait"));
    CHECK(!strcmp(pl_phases[6].name, "Texture upload") && !strcmp(pl_phases[7].name, "Pre-draw (cull)") && !strcmp(pl_phases[9].name, "Detail passes"));
    CHECK(!strcmp(pl_phases[10].name, "Model draw") && !strcmp(pl_phases[15].name, "PVR wait"));

    /* the rest is the BSP phase minus the timed parts, never negative */
    bs_frame_t f = frame(10000, 4000, 3000, 1000, 10, 2000);
    CHECK(f.part_us[BS_REST] == 2000);
    bs_frame_t g = frame(1000, 800, 400, 0, 10, 0);
    CHECK(g.part_us[BS_REST] == 0);

    /* the cause: the largest BSP part or whole phase, never the Vblank wait */
    uint32_t us;
    CHECK(!strcmp(bs_cause(&f, &us), "BSP transform + light") && us == 4000);
    bs_frame_t d = frame(48000, 5000, 4000, 30000, 10, 3000);   /* a detail store spike (the pool malloc) */
    CHECK(!strcmp(bs_cause(&d, &us), "BSP detail store") && us == 30000);
    bs_frame_t u = frame(8000, 3000, 3000, 0, 6, 25000);        /* a texture upload */
    CHECK(!strcmp(bs_cause(&u, &us), "Texture upload") && us == 25000);
    bs_frame_t idle = frame(0, 0, 0, 0, PL_PHASE_VBLANK, 60000);
    CHECK(strcmp(bs_cause(&idle, &us), "Vblank wait") != 0);

    /* the window: the slowest frame kept, a slow frame kept past the window reset */
    bs_state_t s;
    bs_reset(&s);
    CHECK(bs_wants_heap(&s, &f));               /* the first frame is the window's slowest */
    f.heap_kb = 900;
    bs_feed(&s, &f);
    CHECK(!bs_wants_heap(&s, &g));              /* faster, not slow: no mallinfo */
    bs_feed(&s, &g);
    CHECK(s.worst.frame_us == f.frame_us && s.worst.heap_kb == 900 && s.n == 2 && !s.have_slow);
    CHECK(s.sum_part[BS_XFORM] == 4800 && s.sum_bsp == 11000);
    CHECK(d.frame_us >= BS_SLOW_US);
    CHECK(bs_wants_heap(&s, &d));
    bs_feed(&s, &d);
    CHECK(s.have_slow && s.slow_count == 1 && s.since_slow == 0 && s.slow.part_us[BS_DSTORE] == 30000);
    bs_frame_t c = g;
    c.camdiag_slow = 1;                         /* a CAMDIAG crossing is slow whatever its length */
    CHECK(bs_is_slow(&c));
    bs_feed(&s, &c);
    CHECK(s.slow_count == 2 && s.camdiag_count == 1 && s.slow.camdiag_slow);
    bs_window_reset(&s);
    CHECK(s.n == 0 && s.worst.frame_us == 0 && s.have_slow && s.slow_count == 2);
    bs_feed(&s, &g);
    CHECK(s.since_slow == 1);

    /* the view's lines: at most PL_BSP_LINES - 1 (level.c adds the DETAIL store row), the cause on the slow frame */
    char lines[PL_BSP_LINES][120];
    bs_feed(&s, &d);
    const unsigned n = bs_lines(&s, lines);
    CHECK(n + 1 <= PL_BSP_LINES);
    int saw_cause = 0, saw_camdiag = 0;
    for (unsigned i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) < 119);
        saw_cause |= strstr(lines[i], "cause: BSP detail store 30.0 ms") != NULL;
        saw_camdiag |= strstr(lines[i], "CAMDIAG") != NULL;
    }
    CHECK(saw_cause && saw_camdiag);
    char ms[12];
    CHECK(!strcmp(bs_ms(ms, 16667), "16.7") && !strcmp(bs_ms(ms, 0), "0.0") && !strcmp(bs_ms(ms, 49), "0.0") && !strcmp(bs_ms(ms, 50), "0.1"));

    /* Full frame width stays exact; the last fitting rounded value and every larger input stay within 12 bytes. */
    struct { char text[12]; char guard; } bounded = { { 0 }, 'X' };
    CHECK(!strcmp(bs_ms(bounded.text, UINT32_MAX), "4294967.3") && bounded.guard == 'X');
    CHECK(!strcmp(bs_ms(bounded.text, UINT64_C(999999999949)), "999999999.9") && bounded.guard == 'X');
    CHECK(!strcmp(bs_ms(bounded.text, UINT64_C(999999999950)), "overrange") && bounded.guard == 'X');
    CHECK(!strcmp(bs_ms(bounded.text, UINT64_MAX), "overrange") && bounded.guard == 'X');

    /* Ten-digit counters must retain their labels, values and final field without truncation. */
    bs_frame_t wide = { 0 };
    wide.chunks = UINT32_MAX; wide.xform_verts = UINT32_MAX - 1; wide.submit_verts = UINT32_MAX - 2;
    wide.list_full = UINT32_MAX - 3; wide.uploads = UINT32_MAX - 4; wide.upload_fails = UINT32_MAX - 5; wide.packs = UINT32_MAX - 6;
    CHECK(bs_frame_lines(&wide, lines, 0) == 5);
    CHECK(!strcmp(lines[3], "  chunks 4294967295 xform 4294967294 sent 4294967293 full 4294967292 upload 4294967291 fail 4294967290 pack 4294967289"));
    CHECK(strlen(lines[3]) == 118);
    bs_reset(&s);
    CHECK(bs_lines(&s, lines) >= 3 && strstr(lines[3], "none yet"));

    printf(failures ? "FAILED\n" : "bsp_spike_test: ok\n");
    return failures != 0;
}
