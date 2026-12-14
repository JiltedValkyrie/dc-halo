/* Existing Yamaha ADPCM paks stream directly to AICA. No runtime codec or JSON.
 * Independent clips restart the decoder; concatenating their ADPCM bytes would
 * carry the wrong predictor into the next clip. */
#ifdef _arch_dreamcast
#include <kos.h>
#include "asset_open.h"
#include <dc/sound/stream.h>
#include <dc/sound/sound.h>   /* #492: snd_mem_available (the crash page audio row) */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include <malloc.h>   /* memalign: stream_buffers */
#endif
#include "audio_diag.h"
#include "dialogue.h"
#include "map.h"
#include "spatial.h"
#include "streamread.h"
#include "crash_screen.h"   /* #492: crash_audio_row */
#include "io_prof.h"   /* the IO tab: the clip open is timed (the stage reads are in streamread.h) */

#define CHANNEL_BYTES (16 * 1024)
#define OUT_BYTES (CHANNEL_BYTES / 2)   /* the largest request KOS makes of the callback: half the ring */
/* DIALOGUE_READAHEAD 1 (default): a stream reads its pak through sector-staged views (streamread.h): whole sectors from a sector boundary into a 32 byte aligned 16 KB stage
 * with one fread of an unbuffered file, so KOS takes its multi-sector path instead of one disc command per 2 KB sector. 0: the plain fread of each refill, as before 07_audio_readahead. */
#ifndef DIALOGUE_READAHEAD
#define DIALOGUE_READAHEAD 1
#endif
#define NO_TAG UINT32_MAX
#define PAK_MASK 0x0f       /* entry_t.pak bits 0-3: the pak (music, dialog, cutscene) */
#define PAK_PRIO_SHIFT 4    /* bits 4-6: the snd!'s sound class priority (sound/sound_classes.c, 0 = the index has none: prio_of falls back to dialogue 6, music 2, ambient 1) */
#define PAK_PRIO_MASK 7
#define PAK_DIALOGUE 0x80   /* entry_t.pak bit 7: the snd! is of a scripted dialogue class (tools/assets/build_dialogue.py), the sounds that duck the others */
/* sound_manager.c :729 sound_gain_under_dialog and :3429-3443: while a dialogue class sound plays, the gain of every other class moves toward 0.7 by
 * 0.03 per game tick, and back toward 1.0 by 0.007 per tick (sound_manager_master_gain :1146-1160 multiplies it into each non-dialogue sound). */
#define DUCK_GAIN 0.7f
#define DUCK_DOWN_PER_TICK 0.03f
#define DUCK_UP_PER_TICK 0.007f
#define DUCK_MAX_TICKS 4.0f   /* #492 C1: game ticks one update_duck may move the duck (ambient.c MAX_STEPS); a longer gap moves it 4 ticks' worth */
typedef struct {
    uint32_t tag, offset, size, samples;
    uint16_t rate;
    uint8_t channels, pak;
    uint16_t gain, skip;
    uint32_t mouth_offset, mouth_count;
} entry_t;
typedef struct {
    uint32_t tag, first, mask;
    uint16_t count, previous;
} selection_t;
typedef struct {
    uint32_t tag, start, loop, stop;
    uint16_t gain, reserved;
    uint32_t flags;
} loop_t;
typedef struct {
    snd_stream_hnd_t handle;
    FILE *file;
    const entry_t *entry;
    uint32_t position;
    uint64_t start, end;
    int polled;                 /* this frame's snd_stream_poll answer (dialogue_poll) */
    int active, failed, volume, track_gain;
    uint8_t kind;               /* CH_VOICE: a plain sound the scripts or the voice queue started; CH_LOOP: a looping sound (or its tail); CH_FREE when idle */
    int prio;                   /* the sound class priority of what plays (sound_preempts_sound) */
    /* A scene line with a source object (dialogue_play_at): spatialized from the camera as OpenCE does (spatial.c); dialogue_spatial_update moves fade and pan */
    uint8_t spatial, muted;
    uint32_t source;            /* the source object's index in the scene */
    float min_distance, max_distance, fade;
    float mfade_to, mfade_rate;   /* a looping sound's fade (lsnd fade in / out duration, sound_manager.c ~2700-2790): fade moves to mfade_to by mfade_rate a second; 0 rate: none */
    uint8_t mstopping;            /* the fade out of a sound_looping_stop is running: the channel stops (and plays its tail) when it ends */
    int pan, sent_volume;       /* the AICA pan (128 centre) and volume last sent, -1 none */
    uint64_t born;              /* when the sound (not each loop restart) started: the oldest of equal priority is the one a newcomer replaces */
    adiag_stream_t dg;          /* the wall-clock model of this stream's AICA ring (audio_diag.h) */
    /* The fill callback's output: two halves of OUT_BYTES, used in turn (flip). KOS hands a 32 byte aligned buffer straight to the G2 DMA and returns before it ends,
     * and snd_stream_fill calls the callback for the next block BEFORE it waits for that DMA (snd_stream.c:717 against :727; snd_stream_start_type fills both halves of
     * the ring back to back). One buffer was overwritten under the DMA that was still reading it; the DMA of block n now reads one half while block n + 1 is written
     * into the other, and block n - 1's DMA has ended before block n's starts (stream_sem). The rest of the buffer, CHANNEL_BYTES from its start, is the stage the pak is
     * read into (streamread.h; with DIALOGUE_READAHEAD 0 the raw bytes of one refill, up to 16 KB for a stereo clip). */
    uint8_t flip;
    uint32_t file_len;          /* the pak's length (start_channel): the read limit of a chained clip */
    uint32_t chains;            /* LOOP_GAPLESS passes joined in this stream since its start */
    uint32_t chained_ms;        /* their length: the prefill may join passes before start_channel sets the end (snd_stream_start_adpcm fills both ring halves) */
    sread_t sr;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    uint8_t *buffer;            /* F-MP-OFFSET: its share of stream_buffers, dialogue_init to dialogue_shutdown (a match never starts this module: 128 KB off the MP ELF's BSS) */
#else
    uint8_t buffer[CHANNEL_BYTES * 2] __attribute__((aligned(32)));
#endif
} channel_t;
#define STAGE(c) ((c)->buffer + CHANNEL_BYTES)
enum { CH_FREE = 0, CH_VOICE, CH_LOOP };
_Static_assert(sizeof(entry_t) == 32, "DCDL entry layout");
_Static_assert(sizeof(loop_t) == 24, "DCDL loop layout");
/* Four pooled streams (KOS SND_STREAM_MAX 4 = 4 x 16 KB = the 64 KB reserve): any of them plays a voice sound or a looping sound. OpenCE plays every
 * sound a script starts on its own channel (sound/game_sound.c scripted_sound_new / looping_sound_new): a cutscene layers its foley over its music
 * (x10_music01 + x10_foley1 from tick 2176, x30_music + x30_foley2) and lines overlap (x20 bigboom under keyes03, cor04, flightofficer01, cor05). When all
 * four are busy a newcomer replaces the lowest priority sound it outranks (sound_manager.c sound_find_best_channel :2169-2214, sound_preempts_sound
 * :2139-2165, priorities from sound_classes.c) or is not played. Before 2026-10-22: a voice stream and two loop slots (x10 cut 3 lines and evicted 3
 * loops, x20 cut 5 lines, docs/archive/audio/AUDIO.md "Cutscene audio"). */
#define STREAMS 4
#define KEYON_GRACE_MS 250u   /* F93: a -1 poll this soon after the start is the stale AICA position, not a dead stream */
static channel_t channels[STREAMS];
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static uint8_t *stream_buffers;   /* STREAMS x (CHANNEL_BYTES x 2), 32 byte aligned as the array it replaces (the G2 DMA reads it) */
#endif
static adiag_t diag;          /* real hardware diagnostics, shown on the VERBOSE rows (dialogue_diag_line) */
static unsigned underrun_lines;
static void *index_blob;
static entry_t *entries;
static loop_t *loops;
typedef struct { uint32_t alt_loop, alt_stop; } alt_t;
static alt_t *alts;           /* per loop (DCDL v4): alternate loop and stop (sound_looping_set_alternate) */
static int music_alternate[STREAMS];   /* the channel's looping sound is on its alternate */
static selection_t *selections;
static uint32_t entry_count, loop_count, selection_count, rng;
static uint8_t *mouth_data;
static uint32_t mouth_bytes;
static const loop_t *music_loop[STREAMS];   /* the lsnd channel k plays; NULL: a plain sound tag, a tail or nothing */
static uint32_t music_tag[STREAMS] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };   /* what channel k was started with (an lsnd or a plain sound), NO_TAG none */
#define LOOP_ONCE 1u                /* loop_t.reserved bit 0: the lsnd is "not a loop" (_looping_sound_fake_impulse_sound_bit): its loop sound plays once */
/* Halo: DCE DEPARTURE, not OpenCE (only tools/assets/outpost_music.py writes these bits; build_dialogue.py's campaign rows never do, so every campaign loop restarts as before):
 * bit 1 LOOP_GAPLESS: when the loop sound runs out, fill reads the next pass straight on into the running AICA stream (chain_next): no stop, no fopen, no prefill, no gap.
 *   The next sound must be a mono clip of the same rate in the same pak; otherwise, and for a "once" row, the channel ends and restarts as before (dialogue_poll).
 * bit 2 LOOP_PLAYLIST: after every pass the row swaps to its alternate loop sound and back (OUTPOST QUARANTINE: HOLD THE DOOR, THE WELD GIVES WAY, HOLD THE DOOR, ...).
 * ADPCM note (this file's header): the decoder carries its predictor across the join, so the clips are songs that end in digital silence (outpost_music.py trims them to
 * 0.1 s of it), where the decoder is at the state a fresh clip starts from. */
#define LOOP_GAPLESS 2u
#define LOOP_PLAYLIST 4u
/* bits 4-9 the lsnd's fade out duration, bits 10-15 its fade in duration, both in half seconds (tools/assets/build_dialogue.py; OpenCE sound_manager.c ~2700-2790: a start fades in over the first, a stop fades out over the second). */
#define LOOP_FADE_MASK 0xFFF0u
#define LOOP_STOPS_MUSIC 8u         /* the lsnd flag _looping_sound_stops_music_bit (game_sound.c:758-794 scripted_looping_sound_start): starting it stops every other scripted looping sound */
#define LOOP_BITS (LOOP_ONCE | LOOP_GAPLESS | LOOP_PLAYLIST | LOOP_STOPS_MUSIC | LOOP_FADE_MASK)
static float loop_fade_out(const loop_t *l) { return (float)((l->reserved >> 4) & 63u) * 0.5f; }
static float loop_fade_in(const loop_t *l) { return (float)((l->reserved >> 10) & 63u) * 0.5f; }
static void music_stop_slot(unsigned k);   /* defined with the stop path below */
static uint32_t music_finished = 0xFFFFFFFFu;   /* the lsnd that played out its single loop since dialogue_music_take_finished */
static int last_voice = -1;      /* the channel the newest voice sound started on */
static uint64_t last_voice_born;
static int initialized, last_error, voice_master = 255, music_master = 255;
static float duck = 1.0f;     /* nondialog_gain */
static uint64_t duck_at;      /* when it was last moved (ms), 0 none */
static char directory[160];
static const char *pak_names[] = {"music", "dialog", "cutscene"};
static struct { uint32_t tag; int volume; } voice_queue[16];
static unsigned queue_read, queue_write;

static int clamp_volume(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static selection_t *find_selection(uint32_t tag) {
    uint32_t lo = 0, hi = selection_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (selections[mid].tag < tag) lo = mid + 1; else hi = mid;
    }
    return lo < selection_count && selections[lo].tag == tag ? &selections[lo] : NULL;
}

static const entry_t *find_entry(uint32_t tag, int randomize) {
    uint32_t lo = 0, hi = entry_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (entries[mid].tag < tag) lo = mid + 1; else hi = mid;
    }
    if (lo == entry_count || entries[lo].tag != tag) return NULL;
    if (randomize) {
        selection_t *s = find_selection(tag);
        if (!s) return NULL;
        uint32_t all = s->count == 32 ? UINT32_MAX : (1u << s->count) - 1;
        if ((s->mask & all) == all) {
            s->mask = s->count > 1 && s->previous < s->count ? 1u << s->previous : 0;
        }
        rng = rng * 1664525u + 1013904223u;
        uint32_t pick = (rng >> 8) % s->count;
        unsigned attempts = 0;
        for (;;) {
            if (!(s->mask & (1u << pick))) {
                s->mask |= 1u << pick;
                /* OpenCE tests each new candidate's skip fraction, then
                 * advances; the 17th usable candidate must play. */
                rng = rng * 1664525u + 1013904223u;
                if (attempts++ == 16 || (entries[s->first + pick].skip != 65535 &&
                    (rng >> 16) >= entries[s->first + pick].skip)) break;
            }
            pick = (pick + 1) % s->count;
            if ((s->mask & all) == all) {
                s->mask = s->count > 1 && s->previous < s->count ? 1u << s->previous : 0;
            }
        }
        s->previous = (uint16_t)pick;
        lo = s->first + pick;
    }
    return &entries[lo];
}

void (*dialogue_line_hook)(uint32_t tag, unsigned perm, uint32_t ms);
/* The rank of a voice entry among its tag's entries (the index is sorted by tag, then pak offset): the DCSB key's perm */
static unsigned perm_of(const entry_t *entry) { return (unsigned)(entry - find_entry(entry->tag, 0)); }

static void stop_channel(channel_t *channel) {
    if (channel->active && channel->kind == CH_VOICE && channel->entry && dialogue_line_hook) dialogue_line_hook(channel->entry->tag, perm_of(channel->entry), 0);
    if (channel->active) snd_stream_stop(channel->handle);
    channel->active = 0;
    channel->kind = CH_FREE;
    channel->entry = NULL;
    channel->start = 0;
    channel->end = 0;
    if (channel->file) fclose(channel->file);
    channel->file = NULL;
}

static void apply_volume(unsigned channel) {
    channel_t *c = &channels[channel];
    if (c->active) {
        int master = c->kind == CH_LOOP ? music_master : voice_master;
        int volume = c->volume * master / 255;
        volume = volume * c->entry->gain / 256;
        volume = volume * c->track_gain / 256;
        if (!(c->entry->pak & PAK_DIALOGUE)) volume = (int)((float)volume * duck + 0.5f);   /* every class but the dialogue ones is scaled by the ducking */
        volume = (int)((float)volume * c->fade + 0.5f);   /* the distance fade of a spatialized line */
        if (volume == c->sent_volume) { adiag_volume(&diag, 0, 0); return; }
        c->sent_volume = volume;
        adiag_volume(&diag, timer_ms_gettime64(), 1);
        snd_stream_volume(c->handle, volume);
    }
}

static int dialogue_class_playing(void) {
    for (unsigned i = 0; i < STREAMS; ++i)
        if (channels[i].active && channels[i].entry && (channels[i].entry->pak & PAK_DIALOGUE)) return 1;
    return 0;
}

/* sound_manager.c :3429-3443, once per frame for the game ticks that passed. */
static void update_duck(uint64_t now) {
    float ticks = duck_at && now > duck_at ? (float)(now - duck_at) * 0.03f : 0.0f;   /* 30 game ticks a second */
    if (ticks > DUCK_MAX_TICKS) ticks = DUCK_MAX_TICKS;   /* #492 C1: a stall must not snap the duck (and every music loop's volume) in one call; the rest of the time is dropped, as ambient.c MAX_STEPS */
    duck_at = now;
    const int playing = dialogue_class_playing();
    const float rate = ticks * (playing ? DUCK_DOWN_PER_TICK : DUCK_UP_PER_TICK), delta = (playing ? DUCK_GAIN : 1.0f) - duck;
    const float old = duck;
    duck += delta < -rate ? -rate : delta > rate ? rate : delta;
    if (duck != old)
        for (unsigned i = 0; i < STREAMS; ++i) apply_volume(i);
}

float dialogue_duck_gain(void) { return duck; }

/* The next bytes of the clip: a view into the stage (the read-ahead), or the plain fread of the refill into the stage (DIALOGUE_READAHEAD 0). `avail` bytes at the
 * returned pointer, at least 1; NULL when the pak has nothing there or the read failed. */
#if DIALOGUE_READAHEAD
static const uint8_t *raw_view(channel_t *c, uint32_t offset, size_t want, size_t *avail) {
    (void)want;
    return sread_view(&c->sr, offset, avail);
}
#else
static const uint8_t *raw_view(channel_t *c, uint32_t offset, size_t want, size_t *avail) {
    (void)offset;
    const size_t n = want < CHANNEL_BYTES ? want : CHANNEL_BYTES;
    const size_t got = fread(STAGE(c), 1, n, c->file);
    c->sr.reads++;
    c->sr.bytes += (uint32_t)got;
    *avail = got;
    return got == n ? STAGE(c) : NULL;
}
#endif

static uint32_t duration(const entry_t *entry);
/* LOOP_GAPLESS (Halo: DCE DEPARTURE): channel c has read its clip to the end; its looping sound's next pass (the alternate one after every pass for LOOP_PLAYLIST) becomes the
 * clip the same stream reads on, and the wall-clock end moves by the new clip's length (dialogue_poll's restart then never comes). 1 when c now reads the next clip; 0 when the
 * row has no such bit or the next clip cannot join this stream (another pak, stereo, another rate, outside the pak): the clip ends and dialogue_poll restarts it as before. */
static int chain_next(channel_t *c) {
    const unsigned k = (unsigned)(c - channels);
    const loop_t *l = k < STREAMS ? music_loop[k] : NULL;
    if (c->kind != CH_LOOP || !l || !(l->reserved & LOOP_GAPLESS) || (l->reserved & LOOP_ONCE) || c->failed || !c->entry) return 0;
    const alt_t *a = alts ? &alts[l - loops] : NULL;
    const int has_alt = a && a->alt_loop != NO_TAG;
    const int alternate = (l->reserved & LOOP_PLAYLIST) && has_alt ? !music_alternate[k] : music_alternate[k];
    const entry_t *next = find_entry(alternate && has_alt ? a->alt_loop : l->loop, 1);
    if (!next || (next->pak & PAK_MASK) != (c->entry->pak & PAK_MASK) || next->channels != 1 || c->entry->channels != 1 || next->rate != c->entry->rate ||
        next->offset > c->file_len || next->size > c->file_len - next->offset) return 0;
#if !DIALOGUE_READAHEAD
    if (fseek(c->file, (long)next->offset, SEEK_SET)) return 0;
#endif
    music_alternate[k] = alternate;
    const int prefill = c->end == 0;   /* stop_channel cleared it: start_channel's prefill (it sets the end from chained_ms and sends the volume itself) */
    {   /* the stream plays on that much longer. A late refill loses ring time for good, so the sum alone drifts early and dialogue_poll's now >= end would restart the
         * clip from its start once the loss passes the read lead: the end never falls below now + the ring's playing time + the clip (every byte in the ring plays within
         * one ring of now; mono ADPCM, 2 samples a byte). At most one ring late, and only if a later join fails. */
        const uint64_t d = duration(next), ring_ms = (uint64_t)CHANNEL_BYTES * 2u * 1000u / next->rate;
        const uint64_t floor = timer_ms_gettime64() + ring_ms + d;
        c->end = c->end + d > floor ? c->end + d : floor;
    }
    c->chained_ms += duration(next);
    c->entry = next;
    if (!prefill) apply_volume(k);   /* the new clip's own gain */
    c->position = 0;
    {   /* the stage reads on to the end of the new clip's last sector (start_channel's limit); what it holds stays valid */
        const uint32_t limit = (next->offset + next->size + SREAD_SECTOR - 1) / SREAD_SECTOR * SREAD_SECTOR;
        c->sr.limit = limit < c->file_len ? limit : c->file_len;
    }
    c->chains++;
    printf("Dialogue: gapless loop %lu goes on with sound %lu (join %lu)\n", (unsigned long)l->tag, (unsigned long)next->tag, (unsigned long)c->chains);   /* one line a pass: the boot log shows the join happened in the stream */
    return 1;
}

static void *fill(snd_stream_hnd_t handle, int bytes, int *received) {
    channel_t *c = &channels[0];
    for (unsigned i = 1; i < STREAMS; ++i)
        if (channels[i].handle == handle) c = &channels[i];   /* any pooled stream */
    if (!c->entry || !c->file || bytes <= 0 || (bytes & 3) || (size_t)bytes > OUT_BYTES) {
        static uint8_t rejected_once;   /* named once: KOS asks every refill */
        if (!rejected_once) { rejected_once = 1; printf("Dialogue: stream fill rejected (%s) requested %d bytes cap %u\n", !c->entry ? "no clip" : !c->file ? "no file" : bytes <= 0 ? "empty size" : (bytes & 3) ? "not a multiple of 4" : "over the cap", bytes, (unsigned)OUT_BYTES); }
        c->failed = 1;
        *received = 0;
        return NULL;
    }
    uint8_t *const out = c->buffer + (size_t)(c->flip ^= 1u) * OUT_BYTES;
    /* KOS stereo ADPCM start waits for a second AICA DMA. Demul can leave
     * that wait stuck forever. Take the left ADPCM nibbles and use one DMA.
     * The predictor and sample rate remain valid for the chosen channel. */
    const uint64_t read_start = timer_ms_gettime64();   /* the disc read is the part of a refill that can stall the frame (audio_diag.h) */
    const uint32_t reads_before = c->sr.reads, bytes_before = c->sr.bytes;
    size_t got = 0;   /* ADPCM bytes written to out */
    for (;;) {   /* one clip; a LOOP_GAPLESS row goes on with its next pass in the same block (chain_next) */
        uint32_t want = c->entry->size - c->position;
        const uint32_t capacity = ((uint32_t)bytes - (uint32_t)got) * c->entry->channels;
        if (want > capacity) want = capacity;
        size_t taken = 0;   /* clip bytes read */
        while (taken < want && !c->failed) {
            size_t avail = 0;
            const uint8_t *src = raw_view(c, c->entry->offset + c->position + (uint32_t)taken, want - taken, &avail);
            size_t take = avail < want - taken ? avail : want - taken;
            if (c->entry->channels == 2) take &= ~(size_t)1;   /* a left and a right nibble per byte pair */
            if (!src || !take) { c->failed = 1; break; }
            if (c->entry->channels == 2) {   /* the left nibbles of a stereo clip */
                for (size_t i = 0; i < take; i += 2) out[got++] = (uint8_t)((src[i] >> 4) | (src[i + 1] & 0xf0));
            } else {
                dce_memcpy(out + got, src, take);
                got += take;
            }
            taken += take;
        }
        c->position += (uint32_t)taken;
        if (got >= (size_t)bytes || c->failed || c->position < c->entry->size || !chain_next(c)) break;
    }
    diag.disc_reads += c->sr.reads - reads_before;
    diag.disc_kb += (c->sr.bytes - bytes_before) / 1024u;
    /* Normal EOF is not playback completion: AICA has prefetched samples.
     * Stop by sample duration in poll, otherwise short lines truncate early. */
    if (got < (size_t)bytes) {
        /* ADPCM zero bytes are NOT silence: a stalled poll would ramp the
         * predictor toward full scale. Alternating minimum +/- codes settle
         * the step and hold the last sample level until the timed stop. */
        dce_memset(out + got, 0x08, (size_t)bytes - got);
    }
    *received = bytes;
    {   /* diagnostics: a refill after the key-on is measured with the ring as it was when KOS asked, then the bytes count as fed */
        const uint64_t now = timer_ms_gettime64();
        if (c->dg.keyed) adiag_refill(&diag, &c->dg, read_start, (uint32_t)(now - read_start));
        adiag_stream_fed(&c->dg, (uint32_t)bytes);
    }
    return out;
}

static uint32_t duration(const entry_t *entry) {
    return entry ? (uint32_t)(((uint64_t)entry->samples * 1000 + entry->rate - 1) / entry->rate) : 0;
}

/* The priority of a sound (sound_classes.c): the index's class priority, else dialogue 6, music 2, ambient 1 (an index built before the priority bits). */
static int prio_of(const entry_t *e, unsigned kind) {
    int p = (e->pak >> PAK_PRIO_SHIFT) & PAK_PRIO_MASK;
    return p ? p : (e->pak & PAK_DIALOGUE) ? 6 : kind == CH_LOOP ? 2 : 1;
}

static int start_channel(unsigned channel, uint32_t tag, int volume, int track_gain, unsigned kind, int fresh) {
    channel_t *c = &channels[channel];
    const entry_t *entry = find_entry(tag, 1);
    if (!entry) return last_error = DIALOGUE_MISSING;
    const uint64_t started_at = timer_ms_gettime64();   /* the whole start is a stall of the frame it happens in: fopen walks the iso9660 directories (sectors the cache may have lost), the prefill reads both ring halves */
    char path[192];
    snprintf(path, sizeof(path), "%s/%s.bin", directory, pak_names[entry->pak & PAK_MASK]);
    const uint64_t io_t = IO_T0();
    FILE *file = sh4der_asset_fopen(path, "rb");
    io_open_done(IOS_DIALOGUE, io_t);
    if (!file) return last_error = DIALOGUE_MISSING;
#if DIALOGUE_READAHEAD
    setvbuf(file, NULL, _IONBF, 0);   /* before any read: each stage read goes to iso_read with the aligned stage, not through a 512 byte stdio buffer (discio.h) */
#endif
    if (fseek(file, 0, SEEK_END)) { fclose(file); return last_error = DIALOGUE_IO_ERROR; }
    long length = ftell(file);
    if (length < 0 || entry->offset > (uint32_t)length || entry->size > (uint32_t)length - entry->offset ||
        fseek(file, (long)entry->offset, SEEK_SET)) {
        fclose(file);
        return last_error = DIALOGUE_INVALID;
    }
    if (c->active) diag.steals++;   /* a sound replaces one that still plays (a higher priority newcomer, or the same tag started again) */
    stop_channel(c);
    c->entry = entry;
    c->file = file;
    c->position = 0;
    c->failed = 0;
    c->flip = 0;
    c->file_len = (uint32_t)length;
    c->chains = 0;
    c->chained_ms = 0;
    {   /* the stage reads whole sectors up to the end of the clip's last sector, never into the next clip */
        uint32_t limit = (entry->offset + entry->size + SREAD_SECTOR - 1) / SREAD_SECTOR * SREAD_SECTOR;
        if (limit > (uint32_t)length) limit = (uint32_t)length;
        sread_open(&c->sr, file, STAGE(c), CHANNEL_BYTES, limit);
    }
    c->volume = clamp_volume(volume);
    c->track_gain = track_gain;
    c->kind = (uint8_t)kind;
    c->prio = prio_of(entry, kind);
    c->spatial = c->muted = 0;
    c->fade = 1.0f;
    if (fresh) { c->mfade_rate = 0.0f; c->mstopping = 0; }
    c->pan = 128;               /* snd_stream_start sets the centre */
    c->sent_volume = -1;
    c->active = 1;
    adiag_stream_begin(&c->dg, entry->rate, CHANNEL_BYTES * 2u);   /* the prefill inside snd_stream_start_adpcm feeds it */
    diag.starts++;
    if (!fresh) diag.restarts++;
    snd_stream_queue_enable(c->handle);
    snd_stream_start_adpcm(c->handle, entry->rate, 0);
    apply_volume(channel);
    c->start = timer_ms_gettime64();
    if (fresh) c->born = c->start;
    c->end = c->start + duration(entry) + c->chained_ms;   /* entry: the first clip; a gapless row may have joined more during the prefill */
    snd_stream_queue_go(c->handle);
    adiag_stream_key(&c->dg, c->start);
    adiag_start_time(&diag, (uint32_t)(timer_ms_gettime64() - started_at));
    if (c->failed) { stop_channel(c); return last_error = DIALOGUE_IO_ERROR; }
    return last_error = DIALOGUE_OK;
}

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE   /* CD-R discs: DISCOGRAPHY's fight copies (main.c dg_probe) */
size_t dialogue_index_read(const char *base_dir, uint8_t *out, size_t cap) {
    char path[192];
    snprintf(path, sizeof(path), "%s/dialogue_index.bin", base_dir);
    FILE *file = sh4der_asset_fopen(path, "rb");
    if (!file) return 0;
    const size_t got = fread(out, 1, cap, file);
    fclose(file);
    return got;
}
#endif

int dialogue_init(const char *base_dir) {
    dialogue_shutdown();
    char fallback[64];
    snprintf(fallback, sizeof(fallback), "%s/audio", map_root());
    const char *base = base_dir ? base_dir : fallback;
    if (strlen(base) >= sizeof(directory)) return last_error = DIALOGUE_INVALID;
    strcpy(directory, base);
    char path[192];
    snprintf(path, sizeof(path), "%s/dialogue_index.bin", directory);
    FILE *file = sh4der_asset_fopen(path, "rb");
    if (!file) return last_error = DIALOGUE_MISSING;
    uint32_t head[6];
    if (fread(head, 1, sizeof(head), file) != sizeof(head) || memcmp(head, "DCDL", 4) ||
        head[1] != 4 || !head[2] || head[2] > 8192 || head[3] > 256 || head[4] != sizeof(entry_t) || head[5] != 24) {
        fclose(file);
        return last_error = DIALOGUE_INVALID;
    }
    if (fseek(file, 0, SEEK_END)) { fclose(file); return last_error = DIALOGUE_IO_ERROR; }
    long length = ftell(file);
    size_t fixed = (size_t)head[2] * sizeof(entry_t) + (size_t)head[3] * sizeof(loop_t) + (size_t)head[3] * sizeof(alt_t);
    if (length < 24 || (size_t)length - 24 < fixed) { fclose(file); return last_error = DIALOGUE_INVALID; }
    size_t bytes = (size_t)length - 24;
    if (fseek(file, 24, SEEK_SET)) { fclose(file); return last_error = DIALOGUE_IO_ERROR; }
    index_blob = malloc(bytes);
    if (!index_blob) { fclose(file); return last_error = DIALOGUE_RESOURCE; }
    int bad = fread(index_blob, 1, bytes, file) != bytes || ferror(file);
    fclose(file);
    entry_count = head[2]; loop_count = head[3];
    entries = index_blob;
    loops = (loop_t *)(entries + entry_count);
    alts = (alt_t *)(loops + loop_count);
    mouth_data = (uint8_t *)(alts + loop_count);
    mouth_bytes = (uint32_t)(bytes - fixed);
    for (uint32_t i = 0; i < entry_count && !bad; ++i) {
        const entry_t *e = &entries[i];
        bad = e->tag >= 65536 || (i && entries[i - 1].tag > e->tag) || (e->pak & PAK_MASK) > 2 ||
              e->channels < 1 || e->channels > 2 || e->rate < 4000 || e->rate > 48000 ||
              !e->samples || e->samples > (uint32_t)e->rate * 3600 || e->gain > 256 ||
              (e->offset & 31) || e->offset > INT32_MAX || !e->size ||
              e->size > INT32_MAX - e->offset || (e->channels == 2 && (e->size & 1)) ||
              (uint64_t)e->samples * e->channels != (uint64_t)e->size * 2 ||
              e->mouth_count > 8192 || e->mouth_offset > mouth_bytes || e->mouth_count > mouth_bytes - e->mouth_offset;
    }
    for (uint32_t i = 0; i < loop_count && !bad; ++i) {
        const loop_t *l = &loops[i];
        bad = l->tag >= 65536 || (i && loops[i - 1].tag >= l->tag) || l->gain > 256 ||
              (l->reserved & ~LOOP_BITS) || !l->flags || !find_entry(l->loop, 0) ||
              (l->start != NO_TAG && !find_entry(l->start, 0)) ||
              (l->stop != NO_TAG && !find_entry(l->stop, 0));
    }
    for (uint32_t i = 0; alts && i < loop_count && !bad; ++i)
        bad = (alts[i].alt_loop != NO_TAG && !find_entry(alts[i].alt_loop, 0)) || (alts[i].alt_stop != NO_TAG && !find_entry(alts[i].alt_stop, 0));
    if (bad) { dialogue_shutdown(); return last_error = DIALOGUE_INVALID; }
    for (uint32_t i = 0; i < entry_count;) {
        uint32_t j = i + 1;
        while (j < entry_count && entries[j].tag == entries[i].tag) ++j;
        if (j - i > 32) { dialogue_shutdown(); return last_error = DIALOGUE_INVALID; }
        ++selection_count;
        i = j;
    }
    selections = calloc(selection_count, sizeof(*selections));
    if (!selections) { dialogue_shutdown(); return last_error = DIALOGUE_RESOURCE; }
    for (uint32_t i = 0, group = 0; i < entry_count; ++group) {
        uint32_t j = i + 1;
        while (j < entry_count && entries[j].tag == entries[i].tag) ++j;
        selections[group].tag = entries[i].tag;
        selections[group].first = i;
        selections[group].count = (uint16_t)(j - i);
        selections[group].previous = UINT16_MAX;
        i = j;
    }
    /* KOS snd_stream_init_ex(channels PER STREAM, buffer): every stream plays mono (fill takes the left nibbles of a stereo clip), so 1. It was 2,
     * which gave each stream a stereo AICA buffer and a second hardware voice it never used; four mono streams (KOS SND_STREAM_MAX) fit the 64 KB two
     * stereo ones took. Each stream holds its AICA channel from snd_stream_alloc on (snd_sfx_chn_alloc), idle or not: 4 of the 64. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    stream_buffers = memalign(32, STREAMS * (CHANNEL_BYTES * 2));
    if (!stream_buffers) { dialogue_shutdown(); return last_error = DIALOGUE_RESOURCE; }
    for (unsigned i = 0; i < STREAMS; ++i) channels[i].buffer = stream_buffers + i * (CHANNEL_BYTES * 2);
#endif
    if (snd_stream_init_ex(1, CHANNEL_BYTES) < 0) {
        dialogue_shutdown(); return last_error = DIALOGUE_RESOURCE;
    }
    initialized = 1;
    for (unsigned i = 0; i < STREAMS; ++i) channels[i].handle = SND_STREAM_INVALID;
    for (unsigned i = 0; i < STREAMS; ++i) {
        channels[i].handle = snd_stream_alloc(fill, CHANNEL_BYTES);
        if (channels[i].handle == SND_STREAM_INVALID) {
            dialogue_shutdown(); return last_error = DIALOGUE_RESOURCE;
        }
    }
    rng = 12345;
    adiag_reset(&diag);
    underrun_lines = 0;
    voice_master = music_master = 255;
    duck = 1.0f;
    duck_at = 0;
    last_voice = -1;
    return last_error = DIALOGUE_OK;
}

void dialogue_shutdown(void) {
    if (initialized) {
#if defined(_arch_dreamcast) || defined(IO_PROF_REAL)
        const unsigned long io_worst_ms = (unsigned long)(io_prof.read_worst_us / 1000u);
#else
        const unsigned long io_worst_ms = 0;
#endif
        printf("AUDIO streams end: dry %u runs, refill max %u ms, poll gap max %u ms, steals %u, disc read max %lu ms\n", (unsigned)diag.episodes, (unsigned)diag.fill_ms_max,
               (unsigned)diag.gap_max_ms, (unsigned)diag.steals, io_worst_ms);   /* #492 C2: once a level, the music / voice rings' worst (the refill is the pak read) and the level's longest disc read */
        for (unsigned i = 0; i < STREAMS; ++i) {
            stop_channel(&channels[i]);
            if (channels[i].handle != SND_STREAM_INVALID) snd_stream_destroy(channels[i].handle);
        }
        snd_stream_shutdown();
    }
    dce_memset(channels, 0, sizeof(channels));
    for (unsigned i = 0; i < STREAMS; ++i) channels[i].handle = SND_STREAM_INVALID;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    free(stream_buffers);
    stream_buffers = NULL;
#endif
    free(index_blob);
    free(selections);
    index_blob = NULL; entries = NULL; loops = NULL; alts = NULL; mouth_data = NULL; mouth_bytes = 0; music_finished = NO_TAG;
    for (unsigned k = 0; k < STREAMS; ++k) { music_loop[k] = NULL; music_alternate[k] = 0; music_tag[k] = NO_TAG; }
    selections = NULL;
    initialized = 0; entry_count = loop_count = selection_count = 0;
    queue_read = queue_write = 0;
}

static void clear_loop(unsigned k) { music_loop[k] = NULL; music_tag[k] = NO_TAG; music_alternate[k] = 0; }

static int voice_busy(void) {
    for (unsigned i = 0; i < STREAMS; ++i)
        if (channels[i].active && channels[i].kind == CH_VOICE) return 1;
    return 0;
}

/* The channel a new sound of `priority` plays on (sound_manager.c sound_find_best_channel :2169-2214): a free one (voice sounds from channel 0 up, looping sounds from 3 down), else the one whose sound it outranks
 * (sound_preempts_sound :2139-2165: a higher class priority; equal priority wins only when nearer, and every scene and dialogue sound here is unspatialized,
 * distance 0, so never) with the lowest priority, the oldest among those (OpenCE takes the first channel it finds: its channel order is not kept here,
 * HYPOTHESIS). -1: nothing is outranked and the sound is not played, as OpenCE drops it. */
static int channel_for(int priority, int from_top) {
    int victim = -1;
    for (unsigned n = 0; n < STREAMS; ++n) {
        const unsigned i = from_top ? STREAMS - 1 - n : n;   /* voice sounds fill from channel 0 up, looping sounds from the top down: gameplay keeps its voice on 0 and its music on 3, 2 */
        if (!channels[i].active) return (int)i;
    }
    for (unsigned i = 0; i < STREAMS; ++i) {
        if (channels[i].prio >= priority) continue;
        if (victim < 0 || channels[i].prio < channels[victim].prio || (channels[i].prio == channels[victim].prio && channels[i].born < channels[victim].born))
            victim = (int)i;
    }
    return victim;
}

/* sound_impulse_start (game_sound.c scripted_sound_new :525-583): the previous instance of the same sound definition stops, the new one takes a free
 * channel, else the lowest priority one it outranks. Lines may overlap; the mouth follows the newest. */
int dialogue_play_over(uint32_t tag, int volume) {
    if (!initialized) return last_error = DIALOGUE_MISSING;
    const entry_t *first = find_entry(tag, 0);
    if (!first) return last_error = DIALOGUE_MISSING;
    for (unsigned i = 0; i < STREAMS; ++i)
        if (channels[i].active && channels[i].kind == CH_VOICE && channels[i].entry && channels[i].entry->tag == tag) stop_channel(&channels[i]);
    int channel = channel_for(prio_of(first, CH_VOICE), 0);
    if (channel < 0) return last_error = DIALOGUE_BUSY;
    clear_loop((unsigned)channel);
    int result = start_channel((unsigned)channel, tag, volume, 256, CH_VOICE, 1);
    if (result == DIALOGUE_OK) {
        last_voice = channel; last_voice_born = channels[channel].born;
        if (dialogue_line_hook) dialogue_line_hook(tag, (unsigned)(channels[channel].entry - first), duration(channels[channel].entry));   /* first: the tag's lowest entry */
    }
    return result;
}

/* sound_impulse_start with a source object (game_sound.c scripted_sound_new :546-565, object_impulse_sound_new): the sound is placed at the object's "head" node and
 * heard from the camera. minimum / maximum: the snd!'s distances (the sound class's when the tag has none; sound_definition_get_minimum_distance /
 * _maximum_distance): gain min / d beyond the minimum (the DirectSound maximum is FLT_MAX), nothing beyond the maximum (source_audible :3263-3314), the pan of the
 * listener frame. No source or no distances: unspatialized, as before. dialogue_spatial_update keeps it current. */
int dialogue_play_at(uint32_t tag, int volume, uint32_t source, float minimum, float maximum) {
    int result = dialogue_play_over(tag, volume);
    if (result == DIALOGUE_OK && source != NO_TAG && maximum > 0.0f) {
        channel_t *c = &channels[last_voice];
        c->spatial = 1;
        c->source = source;
        c->min_distance = minimum;
        c->max_distance = maximum;
    }
    return result;
}

/* Once per frame, before dialogue_poll: the camera (position and unit forward / right axes) and, for each spatialized line, where its source object's head is now
 * (resolve returns 0 when the object is not in the scene: the line then plays unspatialized, a HYPOTHESIS: OpenCE's object exists, the port does not know where). */
void dialogue_spatial_update(const float eye[3], const float forward[3], const float right[3], int (*resolve)(uint32_t object, float out[3], void *context), void *context) {
    if (!initialized) return;
    for (unsigned i = 0; i < STREAMS; ++i) {
        channel_t *c = &channels[i];
        if (!c->active || !c->spatial) continue;
        float fade = 1.0f, at[3];
        int pan = 128;
        if (resolve(c->source, at, context)) {
            float d = spatial_gains(eye, forward, right, at, c->min_distance, &fade, &pan);
            if (d > c->max_distance) {
                fade = 0.0f;
                if (!c->muted) printf("Dialogue: tag %lu from object %lu is %.1f wu from the camera, beyond its %.0f wu maximum: inaudible\n", (unsigned long)c->entry->tag,
                                      (unsigned long)c->source, d, c->max_distance);
            }
            c->muted = fade == 0.0f;
        }
        if (fade != c->fade) { c->fade = fade; apply_volume(i); }
        if (pan - c->pan >= 3 || c->pan - pan >= 3) { c->pan = pan; diag.pan_writes++; snd_stream_pan(c->handle, pan, pan); }   /* mono: the first value is the stream's pan */
    }
}

int dialogue_play(uint32_t tag, int volume) {
    if (!initialized) return last_error = DIALOGUE_MISSING;
    if (voice_busy()) return last_error = DIALOGUE_BUSY;
    return dialogue_play_over(tag, volume);
}

void dialogue_stop_tag(uint32_t tag) {
    if (!initialized) return;
    for (unsigned i = 0; i < STREAMS; ++i)
        if (channels[i].active && channels[i].kind == CH_VOICE && channels[i].entry && channels[i].entry->tag == tag) stop_channel(&channels[i]);
}

int dialogue_enqueue(uint32_t tag, int volume) {
    if (!initialized || !find_entry(tag, 0)) return last_error = DIALOGUE_MISSING;
    if (!voice_busy() && queue_read == queue_write) return dialogue_play(tag, volume);
    if (queue_write - queue_read >= 16) return last_error = DIALOGUE_BUSY;
    unsigned slot = queue_write++ % 16;
    voice_queue[slot].tag = tag; voice_queue[slot].volume = clamp_volume(volume);
    return last_error = DIALOGUE_OK;
}

void dialogue_stop(void) {
    if (initialized)
        for (unsigned i = 0; i < STREAMS; ++i)
            if (channels[i].kind == CH_VOICE) stop_channel(&channels[i]);
    queue_read = queue_write = 0;
}
int dialogue_busy(void) { return initialized && voice_busy(); }
uint32_t dialogue_remaining_ms(void) {
    uint64_t now = timer_ms_gettime64(), end = 0;
    for (unsigned i = 0; i < STREAMS; ++i)
        if (channels[i].active && channels[i].kind == CH_VOICE && channels[i].end > end) end = channels[i].end;
    return initialized && end > now ? (uint32_t)(end - now) : 0;
}
uint32_t dialogue_duration_ms(uint32_t tag) { return duration(find_entry(tag, 0)); }

/* The mouth follows the voice sound that started last (the scene's current speaker), and is shut once that one ends even if an older line still plays */
float dialogue_mouth_aperture(void) {
    const channel_t *c = last_voice >= 0 ? &channels[last_voice] : NULL;
    if (!initialized || !c || !c->active || c->kind != CH_VOICE || c->born != last_voice_born || !c->entry || !c->entry->mouth_count || !mouth_data) return 0.0f;
    uint64_t now = timer_ms_gettime64();
    uint32_t tick = (uint32_t)(((now > c->start ? now - c->start : 0) * 30) / 1000);
    if (tick >= c->entry->mouth_count) tick = c->entry->mouth_count - 1;
    return mouth_data[c->entry->mouth_offset + tick] * (1.0f / 255.0f);
}

/* sound_looping_start (game_sound.c scripted_looping_sound_start :758-794): starting the looping sound that already plays restarts it in its channel;
 * a new one takes a free channel, else the lowest priority sound it outranks, else it is not played (music class priority 2: a dialogue line outranks it). */
int dialogue_music_start(uint32_t tag, int volume) {
    printf("MUSIC start tag %lu vol %d%s (caller %p)\n", (unsigned long)tag, volume, initialized ? "" : ": dialogue not up", __builtin_return_address(0));   /* a30 report: almost no music */
    if (!initialized) return last_error = DIALOGUE_MISSING;
    const loop_t *selected = NULL;
    for (uint32_t i = 0; i < loop_count; ++i)
        if (loops[i].tag == tag) { selected = &loops[i]; break; }
    uint32_t sound = selected ? (selected->start == NO_TAG ? selected->loop : selected->start) : tag;
    int k = -1;
    for (unsigned i = 0; i < STREAMS && k < 0; ++i)
        if (music_tag[i] == tag) k = (int)i;
    if (k < 0) {
        const entry_t *first = find_entry(sound, 0);
        if (!first) return last_error = DIALOGUE_MISSING;
        k = channel_for(prio_of(first, CH_LOOP), 1);
        if (k < 0) return last_error = DIALOGUE_BUSY;
    }
    if (selected && (selected->reserved & LOOP_STOPS_MUSIC))   /* scripted_music_stop_all: the other music ends (with its fade out and tail) before this one starts */
        for (unsigned o = 0; o < STREAMS; ++o)
            if ((int)o != k && music_loop[o] && channels[o].kind == CH_LOOP) music_stop_slot(o);
    clear_loop((unsigned)k);
    music_loop[k] = selected;   /* before the start: the prefill of a LOOP_GAPLESS row already joins its next pass (chain_next) */
    int result = start_channel((unsigned)k, sound, volume, selected ? selected->gain : 256, CH_LOOP, 1);
    if (result == DIALOGUE_OK) {
        music_tag[k] = tag;   /* music_alternate: 0 from clear_loop, or where a LOOP_PLAYLIST prefill left it */
        if (selected && loop_fade_in(selected) > 0.0f) {   /* the lsnd's fade in duration: the loop comes up from silence */
            channels[k].fade = 0.0f; channels[k].mfade_to = 1.0f; channels[k].mfade_rate = 1.0f / loop_fade_in(selected);
            apply_volume((unsigned)k);
        }
    } else clear_loop((unsigned)k);
    return result;
}

/* The loop to play next and the tail to play at the end: the alternate ones while sound_looping_set_alternate is on and the sound has them. */
static uint32_t current_loop_sound(unsigned k) {
    const alt_t *a = alts && music_loop[k] ? &alts[music_loop[k] - loops] : NULL;
    return music_alternate[k] && a && a->alt_loop != NO_TAG ? a->alt_loop : music_loop[k]->loop;
}

static uint32_t current_stop_sound(unsigned k, const loop_t *l) {
    const alt_t *a = alts && l ? &alts[l - loops] : NULL;
    return music_alternate[k] && a && a->alt_stop != NO_TAG ? a->alt_stop : l->stop;
}

void dialogue_music_set_alternate(uint32_t tag, int on) {
    if (!initialized) return;
    for (unsigned k = 0; k < STREAMS; ++k) {
        if (!music_loop[k] || music_loop[k]->tag != tag) continue;
        on = on != 0;
        if (on == music_alternate[k]) return;
        const alt_t *a = alts ? &alts[music_loop[k] - loops] : NULL;
        if (!a || a->alt_loop == NO_TAG) return;   /* this sound has no alternate */
        music_alternate[k] = on;
        channel_t *c = &channels[k];
        if (c->active) {   /* OpenCE crossfades; one stream per sound here, so the swap is a cut at once */
            int volume = c->volume;
            const float sfade = c->fade, sto = c->mfade_to, srate = c->mfade_rate;   /* a swap mid fade keeps the fade */
            const int sstop = c->mstopping;
            stop_channel(c);
            if (start_channel(k, current_loop_sound(k), volume, music_loop[k]->gain, CH_LOOP, 0) < 0) { music_loop[k] = NULL; music_tag[k] = NO_TAG; }
            else { c->fade = sfade; c->mfade_to = sto; c->mfade_rate = srate; c->mstopping = sstop; }
        }
        return;
    }
}

uint32_t dialogue_music_take_finished(void) {
    uint32_t tag = music_finished;
    music_finished = NO_TAG;
    return tag;
}

/* sound_looping_stop of channel k: its tail (the stop track) plays in the channel, then it is free */
static void music_stop_slot_now(unsigned k) {
    const loop_t *old = music_loop[k];
    if (old) printf("MUSIC stop slot %u tag %lu\n", k, (unsigned long)old->tag);
    uint32_t stop = old ? current_stop_sound(k, old) : NO_TAG;
    music_loop[k] = NULL;
    music_tag[k] = NO_TAG;
    int volume = channels[k].volume;
    stop_channel(&channels[k]);
    music_alternate[k] = 0;
    if (old && stop != NO_TAG) start_channel(k, stop, volume, old->gain, CH_LOOP, 0);
}

/* sound_looping_stop with the lsnd's fade out duration (sound_manager.c ~2700-2790): the loop fades out over it, then the channel stops and its tail plays; no fade: at once. */
static void music_stop_slot(unsigned k) {
    const loop_t *old = music_loop[k];
    if (old && channels[k].active && channels[k].kind == CH_LOOP && loop_fade_out(old) > 0.0f) {
        if (!channels[k].mstopping) {
            channels[k].mstopping = 1;
            channels[k].mfade_to = 0.0f;
            channels[k].mfade_rate = channels[k].fade / loop_fade_out(old);   /* from where it is: a full level takes the whole duration */
            if (!(channels[k].mfade_rate > 0.0f)) music_stop_slot_now(k);
        }
        return;
    }
    music_stop_slot_now(k);
}

void dialogue_music_stop(void) {
    if (!initialized) return;
    for (unsigned k = 0; k < STREAMS; ++k)
        if (channels[k].kind == CH_LOOP) music_stop_slot(k);
}

void dialogue_music_stop_tag(uint32_t tag) {
    if (!initialized) return;
    for (unsigned k = 0; k < STREAMS; ++k)
        if (music_tag[k] == tag) music_stop_slot(k);
}

void dialogue_music_kill_keep(uint32_t keep) {
    for (unsigned k = 0; k < STREAMS; ++k) {
        if (keep != NO_TAG && music_tag[k] == keep && initialized && channels[k].kind == CH_LOOP && channels[k].active && !channels[k].mstopping) continue;
        clear_loop(k);
        if (initialized && channels[k].kind == CH_LOOP) stop_channel(&channels[k]);
    }
}

void dialogue_music_kill(void) { dialogue_music_kill_keep(NO_TAG); }

void dialogue_set_volumes(int voice, int music) {
    voice_master = clamp_volume(voice); music_master = clamp_volume(music);
    if (initialized) for (unsigned i = 0; i < STREAMS; ++i) apply_volume(i);
}

void dialogue_get_volumes(int *voice, int *music) { *voice = voice_master; *music = music_master; }

static unsigned live_streams(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < STREAMS; ++i) n += channels[i].active;
    return n;
}

/* One stream's snd_stream_poll with the diagnostics around it (audio_diag.h): the margin is read BEFORE the poll refills it, so a hole is not hidden by
 * the refill that fills it. Prints once per underrun on the serial port. */
static int poll_stream(channel_t *c) {
    const uint64_t t0 = timer_ms_gettime64();
    const uint32_t gap = c->dg.last_poll_ms && t0 >= c->dg.last_poll_ms ? (uint32_t)(t0 - c->dg.last_poll_ms) : 0;
    const uint32_t runs = diag.episodes;
    adiag_poll(&diag, &c->dg, t0);
    if (diag.episodes != runs && underrun_lines++ < 24)
        printf("Dialogue: UNDERRUN %s stream tag %lu: the AICA ran %d ms past its data, %lu ms since the last poll, longest fill %lu ms, %u streams live\n",
               c->kind == CH_LOOP ? "music" : "voice", (unsigned long)(c->entry ? c->entry->tag : 0), (int)-adiag_margin_ms(&c->dg, t0), (unsigned long)gap,
               (unsigned long)diag.fill_ms_max, live_streams());
    const int result = snd_stream_poll(c->handle);
    adiag_poll_time(&diag, (uint32_t)(timer_ms_gettime64() - t0));
    return result;
}

/* The VERBOSE rows of the streams, row 0 and 1 (level.c verbose_build). */
size_t dialogue_diag_line(int row, char *out, size_t size) { return adiag_format(&diag, initialized ? live_streams() : 0, row, out, size); }

/* #492: the four streams' AICA volume last sent (- idle), with tags: the tag each plays; dry runs, steals, the duck in %, the music master. tags 0: the crash page's
 * short form (A v v v v Dn Sn K% Mn Rms: 40 of its 46 columns at most, the crash row adds " F" + 4 digits); tags 1: the VERBOSE row (AUD ... DRY ST DK M R, with /tag; level.c adds IO). */
size_t dialogue_volume_line(char *out, size_t size, int tags) {
    if (!out || !size) return 0;
    size_t n = 0;
    int k = snprintf(out, size, tags ? "AUD" : "A");
    for (unsigned i = 0; k >= 0 && (n += (size_t)k) < size && i < STREAMS; ++i) {
        const channel_t *c = &channels[i];
        if (!initialized || !c->active) k = snprintf(out + n, size - n, " -");
        else if (tags) k = snprintf(out + n, size - n, " %d/%lu", c->sent_volume, (unsigned long)(c->entry ? c->entry->tag : 0));
        else k = snprintf(out + n, size - n, " %d", c->sent_volume);
    }
    if (k >= 0 && n < size) {
        if (tags) k = snprintf(out + n, size - n, " DRY %u ST %u DK %d M %d R %u", (unsigned)diag.episodes, (unsigned)diag.steals, (int)(duck * 100.0f + 0.5f), music_master,
                               (unsigned)diag.fill_ms_max);   /* R: the longest ring refill since the level's streams started, ms (the ring is 371 ms) */
        else k = snprintf(out + n, size - n, " D%u S%u K%d M%d R%u", diag.episodes > 99u ? 99u : (unsigned)diag.episodes, diag.steals > 99u ? 99u : (unsigned)diag.steals,
                          (int)(duck * 100.0f + 0.5f), music_master, diag.fill_ms_max > 999u ? 999u : (unsigned)diag.fill_ms_max);   /* counts held at 99, R (the longest refill, ms) at 999: the page's 46 columns */
        if (k >= 0) n += (size_t)k;
    }
    if (k < 0) { out[0] = 0; return 0; }
    return n < size ? n : size - 1;
}

static unsigned keyon_retry_lines;   /* F93 rows, capped */
static uint64_t fade_clock;   /* the poll before this one (the music fades move by the time between polls) */
void dialogue_poll(void) {
    if (!initialized) return;
    uint64_t now = timer_ms_gettime64();
    const uint64_t frame_start = now, prev_clock = fade_clock;
    fade_clock = now;
    update_duck(now);
#ifdef _arch_dreamcast   /* the host tests link no crash page and no AICA allocator */
    static uint64_t crash_row_at;
    if (now - crash_row_at >= 1000u) {   /* #492: the audio state on the crash page, once a second (real hardware has no serial); AICA F: the largest free block, KB */
        crash_row_at = now;
        char row[64];
        const size_t n = dialogue_volume_line(row, sizeof(row), 0);
        snprintf(row + n, sizeof(row) - n, " F%lu", (unsigned long)(snd_mem_available() / 1024u));   /* 4 digits at most: 2 MB */
        crash_audio_row(row);
    }
#endif
    for (unsigned i = 0; i < STREAMS; ++i) {
        channel_t *c = &channels[i];
        const unsigned k = i;
        if (!c->active) {
            if (!music_loop[k]) music_tag[k] = NO_TAG;   /* a plain sound or a tail played out: the channel is free */
            continue;
        }
        if (c->kind == CH_LOOP && c->mfade_rate > 0.0f) {   /* the lsnd's fade: a start fades in, a stop fades out and then stops (and plays its tail) */
            float step = c->mfade_rate * (float)(now - prev_clock) * 0.001f;
            if (prev_clock == 0 || step > 0.5f) step = c->mfade_rate * 0.033f;
            if (c->fade < c->mfade_to) { c->fade += step; if (c->fade >= c->mfade_to) c->fade = c->mfade_to; }
            else { c->fade -= step; if (c->fade <= c->mfade_to) c->fade = c->mfade_to; }
            apply_volume(i);
            if (c->fade == c->mfade_to) {
                c->mfade_rate = 0.0f;
                if (c->mstopping) { music_stop_slot_now(k); continue; }
            }
        }
        if (now >= c->end) {
            int volume = c->volume;
            const entry_t *ended = c->entry;
            const unsigned kind = c->kind;
            const int mstopping_was = c->mstopping;   /* a loop whose fade out is running ends here: no restart */
            stop_channel(c);
            if (kind == CH_LOOP && music_loop[k] && mstopping_was) { music_stop_slot_now(k); }
            else if (kind == CH_LOOP && music_loop[k]) {
                uint32_t next = current_loop_sound(k);
                /* sound_manager.c:3056: a "not a loop" looping sound ends when its loop sound has played (its start sound first, if it has
                 * one); every other one restarts the loop. Without this the cryo exit foley, the combat stinger and the cutscene music
                 * repeated until the next zone change. */
                if ((music_loop[k]->reserved & LOOP_ONCE) && ended && ended->tag == next) {
                    music_finished = music_loop[k]->tag;
                    music_loop[k] = NULL;
                    music_tag[k] = NO_TAG;
                    music_alternate[k] = 0;
                } else if (start_channel(i, next, volume, music_loop[k]->gain, CH_LOOP, 0) < 0) {
                    music_loop[k] = NULL;
                    music_tag[k] = NO_TAG;
                }
            }
        } else if (!c->failed && (c->polled = poll_stream(c)) < 0 && now - c->start < KEYON_GRACE_MS) {
            /* F93: the AICA's position register still holds the channel's last stream until the ARM keys the new one on (snd_stream_queue_go is a command, not a
             * write): KOS snd_stream_poll reads it as past the ring and answers -1 in the first poll. Not a stop OpenCE makes (game_sound.c: an impulse ends only by
             * sound_impulse_stop, a restart of the tag or channel priority): poll again next frame. */
            if (keyon_retry_lines++ < 24)
                printf("Dialogue: %s stream tag %lu poll -1 at %lu ms after key-on: retried\n", c->kind == CH_LOOP ? "music" : "voice",
                       (unsigned long)(c->entry ? c->entry->tag : 0), (unsigned long)(now - c->start));
        } else if (c->failed || c->polled < 0) {
            /* Diagnosis only (x10 cutscene music dropout): why a stream died, and how far into its clip. */
            printf("Dialogue: %s stream stopped early (failed %d) tag %lu at %lu of %lu ms\n", c->kind == CH_LOOP ? "music" : "voice", c->failed,
                   (unsigned long)(c->entry ? c->entry->tag : 0), (unsigned long)(now - c->start), (unsigned long)(c->end - c->start));
            stop_channel(c);
            clear_loop(k);
            last_error = DIALOGUE_IO_ERROR;
        }
    }
    if (!voice_busy() && queue_read != queue_write) {
        unsigned slot = queue_read++ % 16;
        if (dialogue_play_over(voice_queue[slot].tag, voice_queue[slot].volume) < 0)
            queue_read = queue_write; /* explicit error; do not stall forever on missing data */
    }
    adiag_frame_time(&diag, (uint32_t)(timer_ms_gettime64() - frame_start));
}

int dialogue_last_error(void) { return last_error; }
float dialogue_duck_factor(void) { return initialized ? duck : 1.0f; }

uint32_t dialogue_aica_reserved_bytes(void) {
    /* four mono streams use STREAMS x CHANNEL_BYTES = 64 KB, exactly the reservation the sfx build budgets (tools/assets/sfx_areas.py
     * DIALOGUE_STREAMS, sfx_budget_bytes), so every map's preload lists stay valid */
    _Static_assert(STREAMS * CHANNEL_BYTES <= 2u * 2u * CHANNEL_BYTES, "the streams fit the budgeted reservation");
    return initialized ? 2u * 2u * CHANNEL_BYTES : 0;
}
