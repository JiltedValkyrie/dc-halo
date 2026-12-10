#ifndef DCE_CREDITS_CLOCK_H
#define DCE_CREDITS_CLOCK_H

/* The credits roll's clock (hardware boot of batch 9: "the names scrolling up are a bit jumpy"). The text's y is a straight function of the time the roll is at; the roll's time
 * used to be the wall clock read each frame, so a frame that took 2 vblanks instead of 1 made the text jump two steps, and timer jitter made the steps uneven. Now the
 * roll's time advances by a SMOOTHED frame time: an exponential low pass of the vblanks each frame took (shz_lerpf), plus a gentle pull of the error towards the true
 * wall clock, so one late frame is spread over many (no jump), the steps vary by a few percent, the text never moves backwards and it still ends on schedule
 * (credits.h CREDITS_TEXT_OUT). Pure: tests/credits_clock_test.c feeds it jittery frame times. */
typedef struct { float shown, filtered; int started; unsigned frames; } credits_clock_t;

void credits_clock_start(credits_clock_t *clock);
/* Advance by one presented frame: `wall` is the true seconds since the roll began, `vblanks` how many 60 Hz vblanks passed since the previous frame (>= 1 when the
 * frame was paced, 0 is treated as 1). Returns the time to draw this frame at (seconds). */
float credits_clock_step(credits_clock_t *clock, float wall, unsigned vblanks);

#define CREDITS_CLOCK_SMOOTH 0.005f  /* the low pass weight of each frame's duration (about a 200 frame memory, three seconds) */
#define CREDITS_CLOCK_PULL 0.01f     /* the share of the error to the wall clock taken back each frame */
#define CREDITS_CLOCK_SWING 0.10f    /* a step is within this share of the filtered frame time, whatever the error: the text never lurches */

#endif
