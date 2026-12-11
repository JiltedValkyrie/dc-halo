/* OUTPOST story pictures, the portable part (src/outpost_story_art.h): the pack's head, the codes, the picture a scroll position shows, the moving window.
 * Halo: DCE DEPARTURE (not OpenCE). SH4ZAM for the scalar math (shz_fmodf, shz_smoothstepf, shz_lerpf, shz_clampf). */
#include "outpost_story_art.h"
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static int window_ok(const uint16_t w[4]) {
    return w[2] >= CREDITS_ART_UNIT / 10 && w[3] >= CREDITS_ART_UNIT / 10 && (uint32_t)w[0] + w[2] <= CREDITS_ART_UNIT && (uint32_t)w[1] + w[3] <= CREDITS_ART_UNIT;
}

int osa_parse(const uint8_t *head, size_t head_bytes, size_t file_size, osa_pack_t *out) {
    if (!head || !out || head_bytes < 16 || memcmp(head, "DCSA", 4) || rd32(head + 4) != 1) return -1;
    const uint32_t count = rd32(head + 8), start = rd32(head + 12);
    if (count < 1 || count > OSA_MAX) return -1;
    if (start != (16 + count * CREDITS_ART_ROW_BYTES + 31) / 32 * 32 || head_bytes < 16 + count * CREDITS_ART_ROW_BYTES || start > file_size) return -1;
    static osa_pack_t parsed;   /* 2 KB: off the stack (the caller's copy is the result) */
    dce_memset(&parsed, 0, sizeof(parsed));
    parsed.count = count;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = head + 16 + i * CREDITS_ART_ROW_BYTES;
        credits_art_row_t *row = &parsed.row[i];
        row->offset = rd32(r); row->length = rd32(r + 4);
        row->width = rd16(r + 8); row->height = rd16(r + 10);
        row->format = r[12]; row->flags = r[13];
        for (int k = 0; k < 4; k++) { row->start[k] = rd16(r + 14 + 2 * k); row->end[k] = rd16(r + 22 + 2 * k); }
        dce_memcpy(row->name, r + 30, 10);
        row->name[10] = 0;
        const uint32_t bytes = credits_art_bytes(row->format, row->width, row->height);
        if (!bytes || row->length != bytes) return -1;
        if (row->offset < start || row->offset % 32 || row->offset > file_size || row->length > file_size - row->offset) return -1;
        if (!window_ok(row->start) || !window_ok(row->end)) return -1;
    }
    *out = parsed;
    return 0;
}

int osa_find(const osa_pack_t *p, const char *code) {
    if (!p || !code || !code[0]) return -1;
    for (unsigned i = 0; i < p->count && i < OSA_MAX; i++) if (!strcmp(p->row[i].name, code)) return (int)i;
    return -1;
}

void osa_contract_code(unsigned n, char out[OSA_CODE]) {
    if (n >= 1u && n <= 27u) snprintf(out, OSA_CODE, "C%02u", n);
    else out[0] = 0;
}

unsigned osa_doc_codes(unsigned doc, char codes[OSA_PICS][OSA_CODE]) {
    if (doc == OSA_DOC_OPENING || doc == OSA_DOC_ENDING) {
        for (unsigned k = 0; k < OSA_PICS; k++) snprintf(codes[k], OSA_CODE, "%s-%u", doc ? "END" : "OPEN", k + 1u);
        return OSA_PICS;
    }
    if (doc >= 1u && doc <= 27u) { osa_contract_code(doc, codes[0]); return 1; }
    return 0;
}

/* The section heading of each picture, from each picture's "(section: ...)" in docs/archive/outpost/OUTPOST_STORY_ART.md: the opening's (src/outpost_intro_text.c) and the
 * ending's (tools/assets/outpost_story/40_ending.txt). A section named twice holds two pictures. */
static const char *const open_sections[OSA_PICS] = { "BASIS, 2554", "BASIS, 2554", "THE PEACE IS NOT QUIET", "THE PEACE IS NOT QUIET", "WHO CAN GO", "THE LEGEND",
                                                     "FORWARD OUTPOST", "THE NEW RECRUIT" };
static const char *const end_sections[OSA_PICS] = { "THE LONG WATCH", "WHAT HELD", "WHAT HELD", "WHAT CHANGED", "WHAT CHANGED", "THE CORE", "THE VOLUNTEERS",
                                                    "THE NEXT DOOR" };

static int heading_at(const oi_doc_t *d, const char *name, unsigned from) {
    for (unsigned i = from; i < d->count; i++) if (d->lines[i].kind == OI_HEADER && d->lines[i].text && !strcmp(d->lines[i].text, name)) return (int)i;
    return -1;
}
static unsigned next_heading(const oi_doc_t *d, unsigned after) {
    for (unsigned i = after + 1u; i < d->count; i++) if (d->lines[i].kind == OI_HEADER) return i;
    return d->count;
}

unsigned osa_doc_anchors(const oi_doc_t *d, unsigned doc, unsigned anchor[OSA_PICS]) {
    char codes[OSA_PICS][OSA_CODE];
    const unsigned n = osa_doc_codes(doc, codes);
    if (!n) return 0;
    const unsigned lines = d ? d->count : 0u;
    if (n == 1 || !d) { for (unsigned k = 0; k < n; k++) anchor[k] = k * lines / n; return n; }
    const char *const *names = doc == OSA_DOC_ENDING ? end_sections : open_sections;
    unsigned from = 0;
    for (unsigned k = 0; k < n; k++) {
        if (k && !strcmp(names[k], names[k - 1])) {   /* the second picture of a section: its middle */
            const unsigned head = anchor[k - 1];
            anchor[k] = head + (next_heading(d, head) - head) / 2u;
            continue;
        }
        const int at = heading_at(d, names[k], from);
        anchor[k] = at >= 0 ? (unsigned)at : k * lines / n;
        if (k && anchor[k] < anchor[k - 1]) anchor[k] = anchor[k - 1];   /* never before the picture ahead of it */
        if (at >= 0) from = (unsigned)at + 1u;
    }
    return n;
}

int osa_pick(const unsigned anchor[OSA_PICS], unsigned count, uint32_t avail, float scroll) {
    if (count > OSA_PICS) count = OSA_PICS;
    avail &= count >= 32u ? ~0u : (1u << count) - 1u;
    if (!avail) return -1;
    const float mid = (OSA_BAND_MID - OI_BAND_BOTTOM + scroll) / OI_PITCH;   /* the line at the band's middle (outpost_doc_line_y solved for i) */
    int k = 0;
    for (unsigned i = 1; i < count; i++) if ((float)anchor[i] <= mid) k = (int)i;
    for (int i = k; i >= 0; i--) if (avail >> i & 1u) return i;
    for (unsigned i = (unsigned)k + 1u; i < count; i++) if (avail >> i & 1u) return (int)i;
    return -1;
}

void osa_window(const uint16_t start[4], const uint16_t end[4], float t, float uv[4]) {
    const float phase = shz_fmodf(t < 0.0f ? 0.0f : t, 2.0f * OSA_SWEEP_S) * (1.0f / OSA_SWEEP_S);   /* 0..2: out, then back */
    const float s = shz_smoothstepf(phase <= 1.0f ? phase : 2.0f - phase, 0.0f, 1.0f);
    float w[4];
    for (int k = 0; k < 4; k++) w[k] = shz_lerpf((float)start[k], (float)end[k], s) * (1.0f / (float)CREDITS_ART_UNIT);
    uv[0] = shz_clampf(w[0], 0.0f, 1.0f);
    uv[1] = shz_clampf(w[1], 0.0f, 1.0f);
    uv[2] = shz_clampf(w[0] + w[2], 0.0f, 1.0f);
    uv[3] = shz_clampf(w[1] + w[3], 0.0f, 1.0f);
}
