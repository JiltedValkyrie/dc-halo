/* Music files streamed from the CD: format, read-ahead ring, margin accounting (src/musicstream.h). Portable, host tested by tests/musicstream_test.c. */
#include "musicstream.h"
#include "io_prof.h"   /* the IO tab: each ring refill is timed (no-ops off the console) */

#include <string.h>
#include "dce_mem.h"

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int dcm_parse(const uint8_t *head, size_t head_len, uint64_t file_size, dcm_info_t *out) {
    if (!head || !out || head_len < 16) return DCM_SHORT;
    dcm_info_t d;
    if (!memcmp(head, "DCM1", 4)) d.version = 1;
    else if (!memcmp(head, "DCM2", 4)) d.version = 2;
    else return DCM_MAGIC;
    d.rate = le32(head + 4);
    d.loop_byte = le32(head + 8);
    d.payload_bytes = le32(head + 12);
    if (d.version == 2) {
        if (head_len < 20) return DCM_SHORT;
        d.data_offset = le32(head + 16);
        if (d.data_offset < DCM_SECTOR || d.data_offset % DCM_SECTOR || d.data_offset > 32u * DCM_SECTOR) return DCM_OFFSET;
    } else {
        d.data_offset = 16;
    }
    if (d.rate != 22050 && d.rate != 32000 && d.rate != 44100) return DCM_RATE;
    if (!d.payload_bytes || (d.payload_bytes & 3) || d.payload_bytes > MUSIC_PAYLOAD_MAX) return DCM_SIZE;
    if ((d.loop_byte & 3) || d.loop_byte >= d.payload_bytes) return DCM_LOOP;
    if (file_size != (uint64_t)d.data_offset + d.payload_bytes) return DCM_SIZE;   /* truncated or padded copy */
    *out = d;
    return DCM_OK;
}

/* ---- margin accounting ---- */

uint32_t music_half_ms(uint32_t buffer_bytes, uint32_t rate) {
    return rate ? (uint32_t)((uint64_t)(buffer_bytes / 2) * 1000u / ((uint64_t)rate * 2u)) : 0;
}

void music_stats_reset(music_stats_t *s, uint32_t half_ms, uint32_t full_ms) {
    dce_memset(s, 0, sizeof(*s));
    s->half_ms = half_ms;
    s->full_ms = full_ms;
}

void music_stats_skip(music_stats_t *s) { s->primed = 0; }

int music_stats_poll(music_stats_t *s, uint64_t now_ms, uint32_t *gap_ms) {
    int verdict = 0;
    uint32_t gap = 0;
    if (s->primed) {
        gap = now_ms >= s->last_ms ? (uint32_t)(now_ms - s->last_ms) : 0;
        if (gap > s->max_gap_ms) s->max_gap_ms = gap;
        if (s->full_ms && gap > s->full_ms) { s->dry_polls++; s->late_polls++; verdict = 2; }
        else if (s->half_ms && gap > s->half_ms) { s->late_polls++; verdict = 1; }
    }
    s->primed = 1;
    s->last_ms = now_ms;
    s->polls++;
    if (gap_ms) *gap_ms = gap;
    return verdict;
}

void music_stats_gulp(music_stats_t *s, uint32_t ms) {
    s->gulps++;
    if (ms > s->max_gulp_ms) s->max_gulp_ms = ms;
}

size_t music_stats_format(const music_stats_t *s, char *out, size_t size) {
    if (!out || !size) return 0;
    /* LANG DEV BEGIN: the serial stats line, English only (tools/lang_strings.py) */
    int n = snprintf(out, size, "MUSIC poll gap max %u ms (half %u full %u) late %u dry %u | ring miss %u | reads %u (%u off sector) gulps %u max %u ms",
                     (unsigned)s->max_gap_ms, (unsigned)s->half_ms, (unsigned)s->full_ms, (unsigned)s->late_polls, (unsigned)s->dry_polls, (unsigned)s->ring_misses,
                     (unsigned)s->reads, (unsigned)s->unaligned_reads, (unsigned)s->gulps, (unsigned)s->max_gulp_ms);
    /* LANG DEV END */
    if (n < 0) { out[0] = 0; return 0; }
    return (size_t)n < size ? (size_t)n : size - 1;
}

/* ---- one open track ---- */

int music_probe(FILE *f, dcm_info_t *out) {
    uint8_t head[DCM_SECTOR];
    if (!f || fseek(f, 0, SEEK_END)) return DCM_IO;
    const long end = ftell(f);
    if (end < 0 || fseek(f, 0, SEEK_SET)) return DCM_IO;
    const size_t want = (uint64_t)end < sizeof(head) ? (size_t)end : sizeof(head);
    const size_t got = fread(head, 1, want, f);
    fseek(f, 0, SEEK_SET);
    if (got != want) return DCM_IO;
    return dcm_parse(head, got, (uint64_t)end, out);
}

int music_open(music_t *m, FILE *f, uint8_t *mem, music_stats_t *stats) {
    dce_memset(m, 0, sizeof(*m));
    m->file_at = -1;
    if (!f) return DCM_IO;
    const int code = music_probe(f, &m->info);
    if (code != DCM_OK) {
        fclose(f);
        dce_memset(m, 0, sizeof(*m));
        return code;
    }
    m->file = f;
#if MUSIC_READAHEAD
    m->mem = mem;
#else
    (void)mem;
#endif
    m->stats = stats;
    return DCM_OK;
}

void music_close(music_t *m) {
    if (m->file) fclose(m->file);
    dce_memset(m, 0, sizeof(*m));
    m->file_at = -1;
}

/* The next run of the stream, at most `want` bytes, not past the payload end; whole sectors unless it ends there. Returns bytes read into dst, 0 on error. */
static size_t read_run(music_t *m, uint8_t *dst, size_t want, int to_sector) {
    const dcm_info_t *d = &m->info;
    if (m->src >= d->payload_bytes) {
        if (m->once) return 0;   /* the end of a once track: nothing more, music_read pads with silence */
        m->src = d->loop_byte;
    }
    uint64_t len = want;
    const uint64_t left = d->payload_bytes - m->src;
    if (len > left) len = left;
    const uint64_t abs = (uint64_t)d->data_offset + m->src;
    /* off a sector (loop restart, seek, DCM1): this slot takes only the head, so the next run is aligned and streams */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    if (to_sector && abs % DCM_SECTOR && len > DCM_SECTOR - abs % DCM_SECTOR) len = DCM_SECTOR - abs % DCM_SECTOR;
#endif
    uint64_t end = abs + len;
    if (to_sector && len < left && end % DCM_SECTOR) {   /* stop on a sector, the next run starts there */
        const uint64_t aligned = end - end % DCM_SECTOR;
        if (aligned > abs) len = aligned - abs;
    }
    if (m->file_at != (long)abs) {
        if (fseek(m->file, (long)abs, SEEK_SET)) { m->failed = 1; return 0; }
        m->file_at = (long)abs;
    }
    if (m->stats) {
        m->stats->reads++;
        if (abs % DCM_SECTOR) m->stats->unaligned_reads++;
    }
    const uint64_t io_t = IO_T0();   /* the IO tab: a refill is a disc read on the game thread */
    const size_t got = fread(dst, 1, (size_t)len, m->file);
    io_read_done(IOS_MUSIC, io_t, (uint32_t)got);
    m->file_at += (long)got;
    m->src += (uint32_t)got;
    if (got != len) { m->failed = 1; m->file_at = -1; return got; }
    return got;
}

static int produce_slot(music_t *m) {
    if (m->failed || m->count >= MUSIC_SLOTS) return -1;
    const uint32_t tail = (m->first + m->count) % MUSIC_SLOTS;
    const size_t got = read_run(m, m->mem + (size_t)tail * MUSIC_SLOT_BYTES, MUSIC_SLOT_BYTES, 1);
    if (!got || m->failed) return -1;
    m->slot_len[tail] = (uint32_t)got;
    m->count++;
    return 0;
}

int music_prefill(music_t *m) {
    if (!m->mem) return 0;
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    while (m->count < MUSIC_SLOTS) {
        if (m->once && m->src >= m->info.payload_bytes) break;   /* a once track ending inside the ring: not an error, music_read pads silence */
        if (produce_slot(m)) return -1;
    }
#else
    while (m->count < MUSIC_SLOTS)
        if (produce_slot(m)) return -1;
#endif
    return 0;
}

uint32_t music_topup(music_t *m, uint32_t min_free, uint32_t max_fill) {
    if (!m->mem || m->failed) return 0;
    if (MUSIC_SLOTS - m->count < min_free) return 0;
    uint32_t n = 0;
    while (n < max_fill && m->count < MUSIC_SLOTS && !produce_slot(m)) n++;
    return n;
}

size_t music_read(music_t *m, void *dst_, size_t n) {
    uint8_t *dst = dst_;
    size_t done = 0;
    while (done < n && !m->failed) {
        if (!m->mem) {   /* no ring: straight from the file */
            const size_t got = read_run(m, dst + done, n - done, 0);
            done += got;
            if (!got) break;
            continue;
        }
        if (!m->count) {   /* the ring ran dry: wait for a read */
            if (m->stats) m->stats->ring_misses++;
            if (produce_slot(m)) break;
        }
        const uint32_t len = m->slot_len[m->first];
        size_t take = len - m->slot_used;
        if (take > n - done) take = n - done;
        dce_memcpy(dst + done, m->mem + (size_t)m->first * MUSIC_SLOT_BYTES + m->slot_used, take);
        m->slot_used += (uint32_t)take;
        done += take;
        if (m->slot_used == len) {
            m->first = (m->first + 1) % MUSIC_SLOTS;
            m->count--;
            m->slot_used = 0;
        }
    }
    const size_t real = done;
    if (done < n) dce_memset(dst + done, 0, n - done);
    if (m->once && !m->failed && real < n && m->src >= m->info.payload_bytes && !m->count) done = n;   /* a once track past its end is silence, not a failure */
    m->consumed += done;
    return done;
}

void music_seek(music_t *m, uint32_t byte) {
    if (byte > m->info.payload_bytes) byte = m->info.payload_bytes;
    byte &= ~3u;
    m->first = m->count = m->slot_used = 0;
    m->src = byte;
    m->file_at = -1;
    m->consumed = byte;
}

uint32_t music_position(const music_t *m, uint32_t lead_bytes) {
    const uint64_t payload = m->info.payload_bytes;
    uint64_t at = m->consumed > lead_bytes ? m->consumed - lead_bytes : 0;
    if (at < payload) return (uint32_t)at;
    if (m->once || payload <= m->info.loop_byte) return (uint32_t)payload;
    return (uint32_t)(m->info.loop_byte + (at - payload) % (payload - m->info.loop_byte));
}

int music_track_pick(const uint8_t *usable, int count, int wanted) {
    if (wanted >= 0 && wanted < count && usable[wanted]) return wanted;
    return count > 0 && usable[0] ? 0 : -1;
}

int music_track_next(const uint8_t *present, int count, int current) {
    for (int step = 1; step < count; step++) {
        const int i = ((current + step) % count + count) % count;
        if (present[i]) return i;
    }
    return -1;
}
