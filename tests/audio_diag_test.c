/* Host test of src/audio_diag.h: the wall-clock model of an AICA stream ring, the poll / refill verdicts, the per second rates, the row sizes.
 *   gcc -std=c11 -Wall -Wextra -Werror -I src tests/audio_diag_test.c -o out/audio_diag_test.exe */
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "audio_diag.h"

int main(void) {
    adiag_t d;
    adiag_stream_t s;
    adiag_reset(&d);
    assert(d.margin_min_ms == INT32_MAX);
    /* a 16 KB ADPCM ring at 22050 Hz: 32768 samples = 1486 ms, half 743 ms (docs/archive/audio/AUDIO.md) */
    adiag_stream_begin(&s, 22050, 32768);
    assert(adiag_ring_ms(&s) == 1486);
    adiag_stream_fed(&s, 8192);
    adiag_stream_fed(&s, 8192);   /* the prefill: both halves */
    assert(s.fed_samples == 32768);
    assert(adiag_margin_ms(&s, 5000) == 1486);   /* not keyed: it holds all it was fed */
    assert(adiag_poll(&d, &s, 5000) == 0 && d.polls == 0);   /* nothing is measured before the key-on */
    adiag_stream_key(&s, 10000);
    assert(adiag_margin_ms(&s, 10000) == 1486 && adiag_margin_ms(&s, 10500) == 986);
    assert(adiag_poll(&d, &s, 10016) == 0 && d.margin_min_ms == 1470 && d.polls == 1 && d.gap_max_ms == 0);
    assert(adiag_poll(&d, &s, 10050) == 0 && d.gap_max_ms == 34);
    /* KOS asks for data when half the ring is gone: margin 743 on entry is on time */
    adiag_refill(&d, &s, 10743, 40);
    assert(d.refills == 1 && d.early_refills == 0 && d.tight_refills == 0 && d.fill_ms_total == 40 && d.fill_ms_max == 40);
    adiag_stream_fed(&s, 8192);   /* the refill's bytes: +743 ms */
    adiag_refill(&d, &s, 10760, 5);   /* asked again at once: the margin is still 1486 - 760 + 743 = 1469 of 1486: a bogus position */
    assert(d.early_refills == 1 && d.fill_ms_max == 40);
    /* barely in time: margin 100 of 1486 is under an eighth */
    adiag_stream_begin(&s, 22050, 32768);
    adiag_stream_fed(&s, 16384);
    adiag_stream_key(&s, 20000);
    adiag_refill(&d, &s, 20000 + 1486 - 100, 3);
    assert(d.tight_refills == 1);
    /* a late poll: the gap exceeds half the ring, the poll finds the ring dry, one run; a poll with data left ends it */
    adiag_stream_begin(&s, 22050, 32768);
    adiag_stream_fed(&s, 16384);
    adiag_stream_key(&s, 30000);
    adiag_reset(&d);
    assert(adiag_poll(&d, &s, 30020) == 0);
    assert(adiag_poll(&d, &s, 30020 + 800) == 1 && d.late_polls == 1 && d.dry_polls == 0);   /* 800 ms: late, the ring still holds 666 ms */
    assert(adiag_poll(&d, &s, 31600) == 2 && d.dry_polls == 1 && d.episodes == 1 && d.margin_min_ms == 1486 - 1600);   /* the AICA played 114 ms past its data */
    assert(adiag_poll(&d, &s, 31620) == 2 && d.dry_polls == 2 && d.episodes == 1);   /* the same run */
    adiag_stream_fed(&s, 8192);   /* the refill arrives: +743 ms */
    assert(adiag_poll(&d, &s, 31640) == 0 && !s.in_deficit);
    assert(adiag_poll(&d, &s, 31640 + 2000) == 2 && d.episodes == 2);   /* the next hole is a new run */
    /* the margin saturates instead of wrapping */
    s.fed_samples = 0;
    assert(adiag_margin_ms(&s, 30000 + 3000000000ull) == INT32_MIN);
    /* per second rates: the last whole second and the peak */
    adiag_rate_t r;
    memset(&r, 0, sizeof(r));
    adiag_rate_add(&r, 1000, 1);
    adiag_rate_add(&r, 1200, 3);
    assert(r.count == 4 && r.last == 0);
    adiag_rate_add(&r, 2100, 1);   /* a new second: the last is the 4 of the first */
    assert(r.last == 4 && r.peak == 4 && r.count == 1 && r.total == 5);
    adiag_rate_add(&r, 5000, 2);   /* two quiet seconds between: zero, not the older count */
    assert(r.last == 0 && r.peak == 4 && r.count == 2);
    adiag_volume(&d, 100000, 1);
    adiag_volume(&d, 100100, 0);
    assert(d.vol.count == 1 && d.vol_skipped == 1);
    /* the rows fit the screen (about 95 characters) at the values a long session reaches */
    memset(&d, 0, sizeof(d));
    d.margin_min_ms = -12345; d.dry_polls = 99999; d.episodes = 9999; d.late_polls = 99999; d.early_refills = 99999; d.tight_refills = 99999;
    d.gap_max_ms = 99999; d.fill_ms_max = 99999; d.poll_ms_max = 99999; d.frame_ms_max = 99999; d.vol.last = 999; d.vol.peak = 999; d.steals = 99999;
    char row[256];
    d.disc_reads = 99999; d.disc_kb = 999999; d.refills = 99999; d.fill_ms_total = 999999; d.starts = 99999; d.restarts = 99999; d.start_ms_max = 99999;
    for (int i = 0; i < 3; i++) {
        const size_t n = adiag_format(&d, 4, i, row, sizeof(row));
        assert(n == strlen(row) && n > 40 && n <= 105);
    }
    assert(adiag_format(&d, 4, 0, row, 20) == 19);   /* a short buffer is cut, not overrun */
    adiag_reset(&d);
    adiag_format(&d, 0, 0, row, sizeof(row));
    assert(strstr(row, "margin min -1 ms"));   /* no poll measured yet */
    adiag_reset(&d);
    adiag_start_time(&d, 120);
    adiag_start_time(&d, 80);
    assert(d.start_ms_max == 120);   /* the longest start */
    adiag_format(&d, 0, 2, row, sizeof(row));
    assert(strstr(row, "start max 120 ms"));
    puts("audio diag ok");
    return 0;
}
