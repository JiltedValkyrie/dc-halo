/* Title music stays on CD. AICA and SH4 buffers stay bounded.
 * The music is a DCM file (src/musicstream.h) read through a 256 KB read-ahead in main RAM, so a CD that is busy with something else for a while (the model viewer
 * loading a pak) does not starve the AICA buffer; tracks (the title theme, the viewer's songs) play on the one stream. docs/archive/audio/AUDIO.md "Music streaming for the model viewer". */
#include <kos.h>
#include <dc/sound/stream.h>
#include <dc/sound/sfxmgr.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "audio.h"
#include "musicstream.h"
#include "menu_buffers.h"
#include <errno.h>
#include "io_prof.h"   /* the IO tab: music opens are timed */
#include "dce_mem.h"

/* fopen timed for the IO tab (an open walks the iso9660 directories on the game thread). */
static FILE *music_fopen(const char *path, const char *mode) {
    const uint64_t io_t = IO_T0();
    FILE *f = fopen(path, mode);
    if (!f) printf("AUDIO: fopen %s failed, errno %d\n", path, errno);   /* #461: why (ENODEV / ENOENT: the iso9660 root is not read) */
    /* KOS iso9660 advertises 512 B stdio blocks. The music ring already owns
     * aligned 64 KiB buffers: let newlib fread pass those buffers to iso_read
     * directly, before music_probe performs any seek/read. DCM1 and the
     * MUSIC_READAHEAD=0 path still use the same reader and exact file bytes. */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    if (f && setvbuf(f, NULL, _IONBF, 0)) {
        fclose(f);
        f = NULL;
    }
#endif
    io_open_done(IOS_MUSIC, io_t);
    return f;
}

#define BUFFER_BYTES (MUSIC_BUFFER_KB * 1024)   /* per channel; KOS asks for at most this many bytes in one fill (both channels) */
/* The AICA fill buffer (65,536 B): taken in audio_init, freed with the stream (audio_shutdown, drop_music, audio_release_buffers), NULL in a level. It was a static array in
 * the image .bss, so every level carried it (docs/archive/campaign/RAM_DEGRADE_LADDER.md F4). The keep-audio launches (the viewer, the OUTPOST opening) keep the stream and so the buffer. */
static mb_slot_t samples_slot;
static void *alloc32(size_t bytes) { return memalign(32, bytes); }
static snd_stream_hnd_t stream = SND_STREAM_INVALID;
static music_t cur;
static music_stats_t stats;
static uint8_t *ring_mem;
static uint32_t stream_rate;
static int failed, ready, have_music, last_volume = -1, want_volume = 204;
static int player_paused;   /* audio_player_pause: the stream is stopped, pump leaves it alone */
static sfxhnd_t effects[3];

/* The tracks of the one stream. 0 is the title music (assets_build/menu/music.dat, both discs); 1.. are the viewer's songs (menu/gallery_*.dcm,
 * tools/extract-gallery-music.py; 2-4 picks of 2026-10-23), each present only when the disc has it. */
#define TRACKS 6
static const struct { const char *name, *path; } tracks[TRACKS] = {
    { "TITLE THEME", "/cd/music.dat" },
    { "UNDER COVER OF NIGHT", "/cd/gallery_night.dcm" },
    { "PILLAR OF AUTUMN OPENING", "/cd/gallery_opening.dcm" },
    { "THE MAW: LONG ENCOUNTER", "/cd/gallery_long.dcm" },
    { "ENDING", "/cd/gallery_ending.dcm" },
    { "HALO 2 THEME", "/cd/gallery_h2theme.dcm" },   /* AUDIO_TRACK_H2_THEME: the user's own Halo 2 disc (tools/extract-h2-music.py), hidden until unlocked */
};
static unsigned track_hidden = 1u << AUDIO_TRACK_H2_THEME;   /* audio_music_hide */
void audio_music_hide(unsigned mask) { track_hidden = mask; }
static uint8_t track_present[TRACKS];
static int tracks_scanned, track_now;
/* present and not hidden (the current track always counts) */
static void tracks_usable(uint8_t out[TRACKS]) {
    for (int i = 0; i < TRACKS; ++i) out[i] = track_present[i] && (i == track_now || !(track_hidden >> i & 1u));
}

static char stats_label[16] = "MUSIC";
static unsigned underrun_lines;

static void *fill(snd_stream_hnd_t handle, int requested, int *received) {
    (void)handle;
    uint8_t *samples = samples_slot.p;
    /* Installed KOS snd_stream_fill passes BYTES (its header says samples). */
    if (!samples || !have_music || requested < 0 || (requested & 3) || (size_t)requested > BUFFER_BYTES) {
        static uint8_t rejected_once;   /* the refill that stopped the music, named once (it is called every half buffer) */
        if (!rejected_once) { rejected_once = 1; printf("AUDIO: music fill rejected (%s) requested %d bytes cap %u\n", !samples ? "no buffer" : !have_music ? "no music" : requested < 0 ? "negative size" : (requested & 3) ? "not a multiple of 4" : "over the cap", requested, (unsigned)BUFFER_BYTES); }
        failed = 1;
        *received = 0;
        return NULL;
    }
    if (music_read(&cur, samples, (size_t)requested) != (size_t)requested) failed = 1;   /* the rest of the buffer is silence */
    *received = requested;
    return samples;
}

static void set_timing(uint32_t rate) {
    stream_rate = rate;
    stats.half_ms = music_half_ms(BUFFER_BYTES, rate);
    stats.full_ms = 2 * stats.half_ms;
}

static int stream_begin(void) {
    stream = snd_stream_alloc(fill, BUFFER_BYTES);
    if (stream == SND_STREAM_INVALID) return -1;
    snd_stream_start(stream, stream_rate, 1);
    snd_stream_volume(stream, want_volume);
    last_volume = want_volume;
    return 0;
}

static void stream_end(void) {
    if (stream != SND_STREAM_INVALID) {
        snd_stream_stop(stream);
        snd_stream_destroy(stream);
        stream = SND_STREAM_INVALID;
    }
}

void audio_init(void) {
    const char *why = NULL;   /* F-PAUSE-FOOTER-2: a failed init says which step, one serial row per audio_init (the footer "Music unavailable" reads audio_music_ready) */
    if (snd_stream_init_ex(2, BUFFER_BYTES) < 0) { printf("AUDIO: stream init refused, no menu music\n"); return; }
    static const char *paths[] = {"/cd/cursor.pcm", "/cd/forward.pcm", "/cd/back.pcm"};
    for (int i = 0; i < 3; ++i)
        effects[i] = snd_sfx_load_ex(paths[i], 22050, 16, 1);

    tracks_scanned = 0;
    track_now = 0;
    dce_memset(track_present, 0, sizeof(track_present));
    dce_memset(&stats, 0, sizeof(stats));
    snprintf(stats_label, sizeof(stats_label), "MUSIC");
    underrun_lines = 0;
    /* The read-ahead: 256 KB of main RAM while the music runs (freed in audio_shutdown, so a campaign does not carry it). No memory: reads go straight to the buffer. */
    ring_mem = MUSIC_READAHEAD ? memalign(32, MUSIC_RING_BYTES) : NULL;
    /* The DCM header's rate: 44100 since 2026-10-22 (tools/extract-menu-audio.py MUSIC_RATE, the retail rate), 22050 in a file made before. The AICA buffer is bytes, not
     * time: 64 KB per channel (KOS snd_stream.c:408 allocates it per channel) = 0.74 s of 44100 Hz PCM16 (88.2 KB/s a channel), half refilled at a time: a pump may come
     * at most 371 ms late (music_half_ms; #492 C7: this said 0.37 s for the whole buffer). */
    if (!mb_slot_acquire(&samples_slot, BUFFER_BYTES, alloc32)) {   /* no main RAM for the fill buffer: no menu music, never a NULL read (fill checks it too) */
        printf("AUDIO: no main RAM for the %u KB stream buffer, no menu music\n", (unsigned)(BUFFER_BYTES / 1024));
        goto invalid;
    }
    if (music_open(&cur, music_fopen(tracks[0].path, "rb"), ring_mem, &stats) != DCM_OK) { why = "music file did not open"; goto invalid; }
    have_music = 1;
    track_present[0] = 1;
    set_timing(cur.info.rate);
    if (music_prefill(&cur) || failed) { why = "music prefill failed"; goto invalid; }
    if (stream_begin() < 0) { why = "stream did not start"; goto invalid; }
    music_stats_skip(&stats);
    ready = !failed;
    return;
invalid:
    if (why) printf("AUDIO: %s, no menu music\n", why);
    music_close(&cur);
    have_music = 0;
    free(ring_mem);
    ring_mem = NULL;
    mb_slot_release(&samples_slot);   /* no stream was started on this path */
}

/* The fill buffer back to the heap, unless a live stream still reads it (the viewer and the OUTPOST opening play on the title music through their loads): returns the bytes freed.
 * release_menu_buffers() (level.c) calls it at the start of every load path; audio_shutdown() frees it with the stream. Idempotent. */
size_t audio_release_buffers(void) {
    if (stream != SND_STREAM_INVALID) return 0;
    return mb_slot_release(&samples_slot);
}

void audio_shutdown(void) {
    stream_end();
    mb_slot_release(&samples_slot);   /* the stream is gone: nothing polls fill() any more */
    music_close(&cur);
    have_music = 0;
    free(ring_mem);
    ring_mem = NULL;
    for (int i = 0; i < 3; ++i)
        if (effects[i]) {
            snd_sfx_unload(effects[i]);
            effects[i] = 0;
        }
    snd_stream_shutdown();
    ready = 0;
    failed = 0;
    last_volume = -1;
    tracks_scanned = 0;
    player_paused = 0;
}

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISCOGRAPHY's fight copies (CD-R discs, main.c dg_fight_open): audio_shutdown without unloading the menu sounds, so the cursor still clicks while a copy plays on the
 * dialogue streams. Afterwards audio_shutdown + audio_init (the sounds are loaded again). */
void audio_music_release(void) {
    sfxhnd_t keep[3];
    dce_memcpy(keep, effects, sizeof(keep));
    dce_memset(effects, 0, sizeof(effects));
    audio_shutdown();
    dce_memcpy(effects, keep, sizeof(effects));
}
#endif

static void drop_music(void) {
    if (stream != SND_STREAM_INVALID) {
        snd_stream_destroy(stream);
        stream = SND_STREAM_INVALID;
    }
    mb_slot_release(&samples_slot);   /* a dropped stream never restarts without audio_shutdown + audio_init */
    music_close(&cur);
    have_music = 0;
    ready = 0;
    player_paused = 0;
}

/* One pump of the stream. loading: the pump a model load makes after every 64 KB it read (loading_set_tick), 128 KB top-ups. */
static void pump(int loading) {
    if (stream == SND_STREAM_INVALID) return;
    if (player_paused) return;   /* the DISCOGRAPHY player holds the stream stopped */
    uint32_t gap = 0;
    const int verdict = music_stats_poll(&stats, timer_ms_gettime64(), &gap);
    if (verdict && underrun_lines++ < 24)
        printf("%s music underrun: poll gap %u ms, the stream rides out %u ms%s\n", stats_label, (unsigned)gap, (unsigned)stats.half_ms,
               verdict == 2 ? " (the buffer ran dry)" : " (possibly)");
    if (want_volume != last_volume) {
        snd_stream_volume(stream, want_volume);
        last_volume = want_volume;
    }
    if (snd_stream_poll(stream) < 0 || failed) {
        drop_music();
        return;
    }
    if (cur.mem) {   /* the AICA took what it wanted from the ring: read the slots it left empty */
        const uint64_t t0 = timer_ms_gettime64();
        if (loading ? music_topup(&cur, 2, 2) : music_topup(&cur, 1, 1)) music_stats_gulp(&stats, (uint32_t)(timer_ms_gettime64() - t0));
        if (cur.failed) drop_music();
    }
}

void audio_music_set_volume(int volume) { want_volume = volume < 0 ? 0 : volume > 255 ? 255 : volume; }
int audio_music_menu_volume(const menu_t *menu) { return menu->music_enabled ? menu->music_volume * 255 / 10 : 0; }

void audio_update(const menu_t *menu, menu_sound_t event) {
    audio_music_set_volume(audio_music_menu_volume(menu));
    pump(0);
    if (menu->effects_enabled && event >= MENU_MOVE && event <= MENU_BACK && effects[event])
        snd_sfx_play(effects[event], 180, 128);
}

/* Keeps the music stream fed outside the menu loop (level viewer, the model viewer's frames). */
void audio_poll(void) { pump(0); }
void audio_music_loading_tick(void) { pump(1); }

int audio_music_ready(void) { return ready; }

/* ---- tracks ---- */

static void scan_tracks(void) {
    if (tracks_scanned) return;
    tracks_scanned = 1;
    for (int i = 0; i < TRACKS; ++i) {
        if (i == track_now) { track_present[i] = 1; continue; }
        FILE *f = music_fopen(tracks[i].path, "rb");
        dcm_info_t info;
        track_present[i] = f && music_probe(f, &info) == DCM_OK;
        if (f) fclose(f);
    }
}

int audio_music_track_count(void) {
    if (!have_music) return 0;
    scan_tracks();
    uint8_t usable[TRACKS];
    tracks_usable(usable);
    int n = 0;
    for (int i = 0; i < TRACKS; ++i) n += usable[i];
    return n;
}

int audio_music_track(void) { return track_now; }
const char *audio_music_track_name(int track) { return track >= 0 && track < TRACKS ? tracks[track].name : NULL; }

/* The one stream moves to track `next` (no stop, no restart: the old track's last 0.37 s in the AICA buffer plays out); the new index, -1 when it will not open. */
static int switch_track(int next) {
    music_t fresh;
    if (music_open(&fresh, music_fopen(tracks[next].path, "rb"), ring_mem, &stats) != DCM_OK) {
        track_present[next] = 0;
        return -1;
    }
    music_close(&cur);   /* the old track's bytes already in the AICA buffer play out; nothing else reads the ring until the next fill */
    cur = fresh;
    track_now = next;
    if (music_prefill(&cur)) { drop_music(); return -1; }
    if (cur.info.rate != stream_rate) {   /* a file of another rate (the old 22050 Hz title music): the stream restarts at the new rate */
        stream_end();
        set_timing(cur.info.rate);
        if (stream_begin() < 0) { drop_music(); return -1; }
    }
    music_stats_skip(&stats);   /* the prefill was a wait the caller asked for, not a hole */
    return track_now;
}

int audio_music_cycle(void) {
    if (stream == SND_STREAM_INVALID || !have_music) return -1;
    scan_tracks();
    uint8_t usable[TRACKS];
    tracks_usable(usable);
    const int next = music_track_next(usable, TRACKS, track_now);
    return next < 0 ? -1 : switch_track(next);
}

int audio_music_select(int track) {
    if (stream == SND_STREAM_INVALID || !have_music || player_paused) return -1;
    scan_tracks();
    uint8_t usable[TRACKS];
    tracks_usable(usable);
    const int pick = music_track_pick(usable, TRACKS, track);
    if (pick < 0) return -1;
    return pick == track_now ? track_now : switch_track(pick);
}

/* ---- the DISCOGRAPHY player: one DCM file at a time on the title music's stream ---- */

static int player_once;
static uint32_t player_pos;   /* payload byte where a paused track waits */
#define PLAYER_LEAD (BUFFER_BYTES / 4 * 3)   /* bytes the AICA buffer holds ahead of the ear, on average */

int audio_player_probe(const char *path, uint32_t *length_ms) {
    FILE *f = music_fopen(path, "rb");
    dcm_info_t info;
    const int ok = f && music_probe(f, &info) == DCM_OK;
    if (f) fclose(f);
    if (!ok) return -1;
    if (length_ms) *length_ms = (uint32_t)((uint64_t)info.payload_bytes * 1000u / ((uint64_t)info.rate * 4u));
    return 0;
}

static void player_start_stream(void) {
    snd_stream_start(stream, stream_rate, 1);
    snd_stream_volume(stream, want_volume);
    last_volume = want_volume;
    music_stats_skip(&stats);
}

int audio_player_open(const char *path, int once, int paused) {
    if (stream == SND_STREAM_INVALID || !have_music) return -1;
    music_t fresh;
    if (music_open(&fresh, music_fopen(path, "rb"), ring_mem, &stats) != DCM_OK) return -1;
    fresh.once = once != 0;
    music_close(&cur);
    cur = fresh;
    player_once = once != 0;
    if (music_prefill(&cur)) { drop_music(); return -1; }
    player_pos = 0;
    if (cur.info.rate != stream_rate) {
        stream_end();
        set_timing(cur.info.rate);
        if (stream_begin() < 0) { drop_music(); return -1; }
    } else if (player_paused) {
        player_start_stream();   /* it was held: start the new track's stream again */
    }
    player_paused = 0;
    music_stats_skip(&stats);
    if (paused) audio_player_pause(1);
    return 0;
}

void audio_player_set_once(int once) {
    player_once = once != 0;
    if (have_music) cur.once = player_once;
}

void audio_player_pause(int paused) {
    if (!have_music || stream == SND_STREAM_INVALID || (paused != 0) == (player_paused != 0)) return;
    if (paused) {
        player_pos = music_position(&cur, PLAYER_LEAD);
        snd_stream_stop(stream);
        player_paused = 1;
        return;
    }
    music_seek(&cur, player_pos);
    if (music_prefill(&cur)) { drop_music(); player_paused = 0; return; }
    player_start_stream();
    player_paused = 0;
}

uint32_t audio_player_time_ms(void) {
    if (!have_music) return 0;
    const uint32_t at = player_paused ? player_pos : music_position(&cur, PLAYER_LEAD);
    return (uint32_t)((uint64_t)at * 1000u / ((uint64_t)cur.info.rate * 4u));
}

uint32_t audio_player_length_ms(void) {
    return have_music ? (uint32_t)((uint64_t)cur.info.payload_bytes * 1000u / ((uint64_t)cur.info.rate * 4u)) : 0;
}

int audio_player_ended(void) {
    return have_music && cur.once && !player_paused && music_position(&cur, PLAYER_LEAD) >= cur.info.payload_bytes;
}

void audio_player_close(void) {
    if (!have_music && stream == SND_STREAM_INVALID) return;
    player_once = 0;
    if (player_paused) { player_paused = 0; if (stream != SND_STREAM_INVALID) player_start_stream(); }
    music_t fresh;
    if (stream == SND_STREAM_INVALID || music_open(&fresh, music_fopen(tracks[0].path, "rb"), ring_mem, &stats) != DCM_OK) return;
    music_close(&cur);
    cur = fresh;
    track_now = 0;
    if (music_prefill(&cur)) { drop_music(); return; }
    if (cur.info.rate != stream_rate) {
        stream_end();
        set_timing(cur.info.rate);
        if (stream_begin() < 0) { drop_music(); return; }
    }
    music_stats_skip(&stats);
}

/* ---- the margin rows ---- */

void audio_music_stats_reset(const char *label) {
    snprintf(stats_label, sizeof(stats_label), "%s", label ? label : "MUSIC");
    underrun_lines = 0;
    const uint32_t half = stats.half_ms, full = stats.full_ms;
    music_stats_reset(&stats, half, full);
}

void audio_music_stats(audio_music_stats_t *out) {
    out->max_gap_ms = stats.max_gap_ms;
    out->late_polls = stats.late_polls;
    out->dry_polls = stats.dry_polls;
    out->ring_misses = stats.ring_misses;
    out->reads = stats.reads;
    out->unaligned_reads = stats.unaligned_reads;
    out->gulps = stats.gulps;
    out->max_gulp_ms = stats.max_gulp_ms;
    out->half_ms = stats.half_ms;
}

size_t audio_music_stats_line(char *out, size_t size) { return music_stats_format(&stats, out, size); }
