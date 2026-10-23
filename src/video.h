#ifndef DCE_VIDEO_H
#define DCE_VIDEO_H
typedef enum {
    VIDEO_COMPLETE = 0, VIDEO_SKIPPED = 1,
    VIDEO_MISSING = -1, VIDEO_INVALID = -2,
    VIDEO_IO_ERROR = -3, VIDEO_NO_MEMORY = -4, VIDEO_AUDIO_ERROR = -5
} video_result_t;

/* Owns KOS streams during playback. Caller releases other streams/SFX first,
 * recreates afterwards. Names are basenames, e.g. x10; missing captures report
 * error. volume 0..255: mixed movie audio cannot split music/effects volume.
 * START or A skips; an already-held button must be released first. */
video_result_t video_play(const char *name, float xsq, int volume);   /* xsq: the 640x480 frame's squeeze (menu.h video_xsq) */
video_result_t video_check(const char *name);
/* Compatibility for the title's original intro. */
int intro_play(float xsq);
#endif
