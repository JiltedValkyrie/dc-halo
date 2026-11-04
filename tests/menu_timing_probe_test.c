#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
static uint64_t clock_us;
static unsigned clock_reads;
static uint64_t timer_us_gettime64(void) { ++clock_reads; return clock_us; }
#include "menu_timing_probe.h"
menu_timing_probe_t menu_timing_probe;

static int frame(unsigned start_page, unsigned end_page, int leaving) {
    MTP_BEGIN(start_page);
    clock_us += 10; MTP_OUTER(MTP_CONTROLS);
    clock_us += 20; MTP_OUTER(MTP_LOGIC);
    clock_us += 30; MTP_OUTER(MTP_AUDIO);
    clock_us += 40; MTP_OUTER(MTP_LOGIC);
    clock_us += 50; MTP_OUTER(MTP_UI);
    MTP_SCENE_BEGIN();
    clock_us += 60; MTP_SCENE_END(MTP_WAIT);
    clock_us += 70; MTP_SCENE_END(MTP_UPLOAD);
    clock_us += 80; MTP_SCENE_END(MTP_PREPARE);
    clock_us += 90; MTP_SCENE_END(MTP_SUBMIT);
    MTP_OUTER(MTP_SCENE);
    return mtp_finish(&menu_timing_probe, end_page, leaving);
}
int main(void) {
    assert(sizeof(menu_timing_probe_t) <= 104);
    /* A transition discards the whole partial window, including changing frame. */
    for (int i = 0; i < 29; ++i) assert(!frame(1, 1, 0));
    assert(!frame(1, 2, 0));
    assert(menu_timing_probe.frames == 0 && menu_timing_probe.lines == 0);
    for (int i = 0; i < 29; ++i) assert(!frame(2, 2, 0));
    assert(frame(2, 2, 0));
    assert(menu_timing_probe.us[MTP_CONTROLS] == 300);
    assert(menu_timing_probe.us[MTP_LOGIC] == 1800);
    assert(menu_timing_probe.us[MTP_AUDIO] == 900);
    assert(menu_timing_probe.us[MTP_UI] == 1500);
    assert(menu_timing_probe.us[MTP_SCENE] == 9000);
    uint64_t nested = 0;
    for (unsigned i = MTP_WAIT; i < MTP_BUCKETS; ++i) nested += menu_timing_probe.us[i];
    assert(nested == menu_timing_probe.us[MTP_SCENE]);
    /* Launch and wide-test discard; scene calls outside title loop read no clock. */
    assert(!frame(2, 2, 1));
    assert(menu_timing_probe.frames == 0);
    assert(!frame(2, 2, 0));
    MTP_DISCARD();
    assert(menu_timing_probe.frames == 0);
    unsigned reads = clock_reads;
    MTP_SCENE_BEGIN(); MTP_SCENE_END(MTP_SUBMIT);
    assert(clock_reads == reads);
    /* Time spent printing cannot leak into next frame. */
    clock_us += 999999;
    for (int line = 1; line < 10; ++line) {
        for (int i = 0; i < 29; ++i) assert(!frame(2, 2, 0));
        assert(frame(2, 2, 0));
        assert(menu_timing_probe.us[MTP_CONTROLS] == 300);
    }
    reads = clock_reads;
    for (int i = 0; i < 100; ++i) assert(!frame(3, 3, 0));
    assert(menu_timing_probe.lines == 10 && clock_reads == reads);
    return 0;
}
