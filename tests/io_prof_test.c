/* Host test for src/io_prof.h: the hooks charge time and bytes to the right source, a frame folds into the window, the window publishes after IO_WINDOW frames with the worst frame kept,
 * and the host build of the portable stream code (no IO_PROF_REAL) compiles the hooks to nothing. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint64_t fake_now;
#define IO_NOW() (fake_now)
#define IO_PROF_REAL 1
#include "io_prof.h"

io_prof_t io_prof;

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    memset(&io_prof, 0, sizeof(io_prof));
    /* one read of 16 KB that takes 120 ms charged to music, one open of 3 ms to dialogue, a context switch to sfx and back */
    fake_now = 1000; uint64_t t0 = IO_T0(); fake_now += 120000; io_read_done(IOS_MUSIC, t0, 16384);
    fake_now += 10; t0 = IO_T0(); fake_now += 3000; io_open_done(IOS_DIALOGUE, t0);
    CHECK(io_prof.cur[IOS_MUSIC].reads == 1 && io_prof.cur[IOS_MUSIC].bytes == 16384 && io_prof.cur[IOS_MUSIC].read_us == 120000 && io_prof.cur[IOS_MUSIC].read_worst_us == 120000);
    CHECK(io_prof.cur[IOS_DIALOGUE].opens == 1 && io_prof.cur[IOS_DIALOGUE].open_us == 3000 && io_prof.cur[IOS_DIALOGUE].reads == 0);
    CHECK(io_ctx_cur() == IOS_FILES);
    const unsigned old = io_ctx_set(IOS_SFX);
    CHECK(old == IOS_FILES && io_ctx_cur() == IOS_SFX);
    io_ctx_set(old);
    CHECK(io_ctx_cur() == IOS_FILES);
    CHECK(io_acc_total_us(io_prof.cur) == 123000);
    io_prof_frame_end(&io_prof, 500000);
    CHECK(io_prof.last_us == 123000 && io_prof.last[IOS_MUSIC].read_us == 120000 && io_acc_total_us(io_prof.cur) == 0);   /* the hitch log reads last; cur starts again */
    CHECK(io_prof.win.frames == 1 && io_prof.win.io_frames == 1 && io_prof.win.worst_frame_us == 123000 && io_prof.win.worst_frame_len_us == 500000);
    CHECK(io_prof.read_worst_us == 120000);   /* #492 AUD row IO: the longest read since the load (the 3 ms open is not a read) */
    /* a smaller IO frame does not replace the worst; a frame without IO counts as a frame only; two reads keep the longest */
    fake_now = 0; t0 = IO_T0(); fake_now += 2000; io_read_done(IOS_FILES, t0, 100);
    t0 = IO_T0(); fake_now += 7000; io_read_done(IOS_FILES, t0, 200);
    io_prof_frame_end(&io_prof, 20000);
    io_prof_frame_end(&io_prof, 16000);
    CHECK(io_prof.win.frames == 3 && io_prof.win.io_frames == 2 && io_prof.win.worst_frame_us == 123000);
    CHECK(io_prof.win.sum[IOS_FILES].reads == 2 && io_prof.win.sum[IOS_FILES].read_worst_us == 7000 && io_prof.win.sum[IOS_FILES].bytes == 300);
    CHECK(io_prof.read_worst_us == 120000);   /* a shorter read keeps the longest */
    CHECK(!io_prof.valid);
    for (unsigned f = 3; f < IO_WINDOW; f++) io_prof_frame_end(&io_prof, 16000);
    CHECK(io_prof.valid && io_prof.out.frames == IO_WINDOW && io_prof.out.io_frames == 2 && io_prof.out.worst_frame_us == 123000 && io_prof.out.worst_frame[IOS_MUSIC].read_us == 120000);
    CHECK(io_prof.out.wall_us == 500000u + 20000u + 16000u * (IO_WINDOW - 2u));
    CHECK(io_prof.win.frames == 0 && io_prof.win.worst_frame_us == 0);   /* the next window starts empty */
    /* a load's reads: io_prof_reset empties the open frame and the window, keeps the published window and the context */
    fake_now = 0; t0 = IO_T0(); fake_now += 900000; io_read_done(IOS_FILES, t0, 4096);
    io_prof_frame_end(&io_prof, 16000);
    io_ctx_set(IOS_SFX);
    t0 = IO_T0(); fake_now += 400000; io_read_done(IOS_FILES, t0, 1);   /* the load: never closed by a frame */
    io_prof_reset(&io_prof);
    CHECK(io_acc_total_us(io_prof.cur) == 0 && io_prof.win.frames == 0 && io_prof.win.worst_frame_us == 0 && io_prof.win.wall_us == 0);
    CHECK(io_prof.valid && io_prof.out.frames == IO_WINDOW && io_ctx_cur() == IOS_SFX);
    CHECK(io_prof.read_worst_us == 900000);   /* the played 900 ms read stays over a reset (a cutscene start); the never closed load read is not counted */
    io_prof.read_worst_us = 0;   /* level.c: the level load clears it after io_prof_reset */
    io_ctx_set(IOS_FILES);
    io_prof_frame_end(&io_prof, 16000);
    CHECK(io_prof.last_us == 0 && io_prof.win.io_frames == 0);   /* the first gameplay frame after the load shows no io */
    t0 = IO_T0(); fake_now += 2000000; io_read_done(IOS_SAVE, t0, 512); io_prof_frame_end(&io_prof, 16000);
    CHECK(io_prof.read_worst_us == 0);   /* a VMU save is not a disc read */
    CHECK(sizeof(io_prof_t) < 2048);   /* bss, always resident */
    if (failures) { printf("io_prof_test: %d failure(s)\n", failures); return 1; }
    printf("io_prof_test: ok\n");
    return 0;
}
