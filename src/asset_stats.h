#ifndef ASSET_STATS_H
#define ASSET_STATS_H
/* The ASSETS debug tier (DEBUG INFO: OFF / SIMPLE / VERBOSE / ASSETS): what each model in view costs this frame, one compact row per asset.
 *
 * Port diagnostics only (docs/archive/build/PROFILING.md "ASSETS"): nothing here feeds gameplay, drawing or any budget. level.c draw_part adds the vertices and triangles
 * of every part it draws to the row of the part's model (verts = vertices transformed for it, every pass included: the base pass, a reflection or detail pass
 * transforms them again, which is the real SH4 cost; tris = the triangles the part's loop looked at, PARTS row's count), draw_models counts the placements that
 * drew a part and how many were the far mesh. A model with no placement (the first person weapon) shows no count.
 *
 * The codename is the last component of the tag path ("h oxy tank"), with its folder in front when that is "fp" or shorter than 3 characters.
 * The table keeps ASSET_STATS_ROWS models; later ones are summed in over_*. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ASSET_STATS_ROWS 64
#define ASSET_CODENAME 13

typedef struct { uint32_t tag, verts, tris; uint16_t inst, far_inst; } asset_stat_t;
typedef struct {
    asset_stat_t row[ASSET_STATS_ROWS];
    unsigned n;
    uint32_t over_models, over_verts, over_tris;   /* models past the table: how many were left out, and what they drew */
    uint32_t total_verts, total_tris;              /* every part of the frame, kept rows and over alike */
} asset_stats_t;

static inline void asset_stats_clear(asset_stats_t *s) { memset(s, 0, sizeof(*s)); }

static inline asset_stat_t *asset_stats_find(asset_stats_t *s, uint32_t tag) {
    for (unsigned i = 0; i < s->n; i++) if (s->row[i].tag == tag) return &s->row[i];
    return NULL;
}

/* One drawn part of model `tag`. */
static inline void asset_stats_part(asset_stats_t *s, uint32_t tag, uint32_t verts, uint32_t tris) {
    s->total_verts += verts; s->total_tris += tris;
    asset_stat_t *r = asset_stats_find(s, tag);
    if (!r) {
        if (s->n >= ASSET_STATS_ROWS) {   /* a model past the table: it is only counted (a rare model seen after 64 others, once per frame at most, is not worth a row) */
            s->over_verts += verts; s->over_tris += tris;
            return;
        }
        r = &s->row[s->n++];
        memset(r, 0, sizeof(*r));
        r->tag = tag;
    }
    r->verts += verts; r->tris += tris;
}

/* A placement of model `tag` drew at least one part; far: it was the far mesh. A placement of a model past the table is not counted. */
static inline void asset_stats_instance(asset_stats_t *s, uint32_t tag, int far_mesh) {
    asset_stat_t *r = asset_stats_find(s, tag);
    if (!r) return;
    if (r->inst < UINT16_MAX) r->inst++;
    if (far_mesh && r->far_inst < UINT16_MAX) r->far_inst++;
}

/* Rows by triangles, then vertices, then tag, most first, into out[ASSET_STATS_ROWS]; returns the count. Insertion sort: at most 64 rows, twice a second. */
static inline unsigned asset_stats_sorted(const asset_stats_t *s, asset_stat_t *out) {
    for (unsigned i = 0; i < s->n; i++) {
        asset_stat_t v = s->row[i];
        unsigned j = i;
        while (j > 0 && (out[j - 1].tris < v.tris || (out[j - 1].tris == v.tris && (out[j - 1].verts < v.verts || (out[j - 1].verts == v.verts && out[j - 1].tag > v.tag))))) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = v;
    }
    return s->n;
}

/* The codename of a tag path into out[n] (n >= 2): see the header comment. A NULL path gives "#<tag>". */
static inline const char *asset_codename(const char *path, uint32_t tag, char *out, size_t n) {
    if (!path || !*path) { snprintf(out, n, "#%lu", (unsigned long)tag); return out; }
    const char *start[4];   /* the last four components of the path */
    size_t len[4];
    unsigned count = 0;
    for (const char *p = path;;) {
        const char *q = p;
        while (*q && *q != '\\' && *q != '/') q++;
        if (count == 4) { memmove(start, start + 1, 3 * sizeof(start[0])); memmove(len, len + 1, 3 * sizeof(len[0])); count = 3; }
        start[count] = p; len[count] = (size_t)(q - p); count++;
        if (!*q) break;
        p = q + 1;
    }
    const unsigned last = count - 1;
    int folder = -1;   /* a component shorter than 3 characters ("fp" in "...\sniper rifle\fp\fp") is not a name: the folder in front says what it is */
    for (int k = (int)last - 1; len[last] < 3 && k >= 0 && folder < 0; k--) if (len[k] >= 3) folder = k;
    const int room = (int)ASSET_CODENAME - 1 - (int)len[last];   /* the folder is cut, never the component */
    if (folder >= 0 && room >= 3) snprintf(out, n, "%.*s/%.*s", room < (int)len[folder] ? room : (int)len[folder], start[folder], (int)len[last], start[last]);
    else snprintf(out, n, "%.*s", (int)len[last], start[last]);
    if (strlen(out) > ASSET_CODENAME && n > ASSET_CODENAME) out[ASSET_CODENAME] = 0;
    return out;
}

/* One table cell, ASSET_CELL_WIDTH characters: "h oxy tank   59x  4412v  2950t" (name 13, count 3 + a far flag: ' ' all near, 'f' all far, '~' both; verts and tris
 * right aligned to 5, 'k' units from 10000: "12.3kv"). */
#define ASSET_CELL_WIDTH 31
static inline void asset_count_text(char *out, size_t n, uint32_t v) {   /* 4412, 12.3k, 123k */
    if (v >= 100000u) snprintf(out, n, "%luk", (unsigned long)(v / 1000u));
    else if (v >= 10000u) snprintf(out, n, "%lu.%lu" "k", (unsigned long)(v / 1000u), (unsigned long)(v / 100u % 10u));
    else snprintf(out, n, "%lu", (unsigned long)v);
}
static inline void asset_cell(char *out, size_t n, const asset_stat_t *r, const char *name) {
    char v[24], t[24], c[24];
    asset_count_text(v, sizeof(v), r->verts);
    asset_count_text(t, sizeof(t), r->tris);
    if (r->inst) snprintf(c, sizeof(c), "%u", (unsigned)r->inst); else snprintf(c, sizeof(c), "-");
    snprintf(out, n, "%-13.13s %3.3sx%c%5.5sv%5.5st", name, c, r->inst == 0 ? ' ' : r->far_inst == 0 ? ' ' : r->far_inst == r->inst ? 'f' : '~', v, t);
}
#endif
