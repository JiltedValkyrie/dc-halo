/* Loader fuzz (Junior 2026-11-14): the parsers behind the loaders added with #344 and the CLASSIC + MOUSE settings byte, fed truncated, garbage and mutated blobs.
 * Every blob sits at the END of its own page with a PAGE_NOACCESS page behind it, so a read one byte past the end is an access violation (MinGW has no ASan); built with the UBSan trap wrapper
 * the arithmetic and array bounds trap too. Seeds come from the real bake tools (argv: lines image, story image). What is run on a blob that opens: every accessor the game uses. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "lang.h"
#include "outpost_chat.h"
#include "outpost_story.h"
#include "settings.h"
#include "dcmd_fit.h"

static uint32_t rng_state = 0x12345679u;
static uint32_t rnd(void) { rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5; return rng_state; }

/* n bytes ending flush against an unreadable page */
static uint8_t *guarded_at(const uint8_t *src, size_t n, size_t align) {
#ifdef _WIN32
    const size_t page = 4096, span = (n + page - 1) / page * page + page;
    uint8_t *base = VirtualAlloc(NULL, span + page, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!base) { fprintf(stderr, "VirtualAlloc failed\n"); exit(2); }
    DWORD old;
    VirtualProtect(base + span, page, PAGE_NOACCESS, &old);
    uint8_t *p = base + span - n;
    p -= (uintptr_t)p % align;   /* a table the game reads as u32 words comes from malloc: aligned (up to align - 1 slack bytes behind it) */
    if (n) memcpy(p, src, n);
    return p;
#else
    uint8_t *p = malloc(n ? n : 1);
    if (n) memcpy(p, src, n);
    return p;
#endif
}

static uint8_t *guarded(const uint8_t *src, size_t n) { return guarded_at(src, n, 1); }

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot read %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n ? *n : 1);
    if (fread(b, 1, *n, f) != *n) exit(2);
    fclose(f);
    return b;
}

static volatile uint32_t sink;
static void touch(const char *s) { sink += (uint32_t)strlen(s); }

static void run_lines(const uint8_t *seed, size_t n) {
    uint8_t *d = guarded(seed, n);
    oct_img_t im;
    if (oct_img_open(&im, d, n)) {
        for (unsigned i = 0; i < im.count; i++) touch(oct_rec_text(&im, i));
        for (unsigned o = 0; o < 80; o += 7) for (unsigned t = 0; t < 40; t += 3) sink += oct_lower_bound(&im, o, t);
    }
}

static void run_story(const uint8_t *seed, size_t n) {
    uint8_t *d = guarded(seed, n);
    ost_img_t im;
    if (!ost_open(&im, d, n)) return;
    static ost_doc_t doc;
    for (unsigned id = 0; id < 200; id++) {
        if (ost_load_doc(&im, id, &doc)) { touch(doc.doc.title); for (unsigned i = 0; i < doc.doc.count; i++) touch(doc.line[i].text); }
        const char *t[3];
        for (unsigned kind = 0; kind < 6; kind++) { int c = ost_short(&im, kind, id, t); for (int i = 0; i < c; i++) touch(t[i]); }
    }
}

/* a table with `keys` sorted hashes, each pointing at its own NUL ended text */
static size_t lang_seed(uint8_t *out, unsigned keys) {
    uint32_t *w = (uint32_t *)out;
    char text[64];
    size_t bytes = 0;
    for (unsigned i = 0; i < keys; i++) {
        w[3 + 2 * i] = 100u + 7u * i;
        w[3 + 2 * i + 1] = (uint32_t)bytes;
        bytes += (size_t)snprintf(text, sizeof text, "text %u", i) + 1;
        memcpy(out + 12 + 8 * keys + (bytes - strlen(text) - 1), text, strlen(text) + 1);
    }
    w[0] = LANG_MAGIC; w[1] = keys; w[2] = (uint32_t)bytes;
    return 12 + 8 * (size_t)keys + bytes;
}
static void run_lang(const uint8_t *seed, size_t n) {
    uint8_t *d = guarded_at(seed, n, 8);
    if (lang_use_blob(LANG_BLOB_H, d, n) == 0) {
        char en[24];
        for (unsigned i = 0; i < 60; i++) { snprintf(en, sizeof en, "text %u", i); touch(lang_level_find(en)); }
        lang_use_blob(LANG_BLOB_H, NULL, 0);
    }
}

/* settings: every length of a save, every byte of the new CLASSIC + MOUSE byte and the version byte */
static void run_settings(const uint8_t *seed, size_t n) {
    uint8_t *d = guarded(seed, n);
    static menu_t m;
    menu_init(&m);
    (void)settings_apply_saved(&m, d, n);
}

static void mutate(uint8_t *b, size_t n) {
    if (!n) return;
    switch (rnd() % 4) {
    case 0: for (unsigned k = 1 + rnd() % 4; k; k--) b[rnd() % n] = (uint8_t)rnd(); break;
    case 1: b[rnd() % n] ^= (uint8_t)(1u << (rnd() & 7)); break;
    case 2: { const size_t at = rnd() % n; const uint32_t v = rnd() & 1 ? 0xffffffffu : rnd(); for (int i = 0; i < 4 && at + (size_t)i < n; i++) b[at + i] = (uint8_t)(v >> 8 * i); break; }
    default: { const size_t at = rnd() % (n < 16 ? n : 16); b[at] = (uint8_t)rnd(); break; }   /* the header */
    }
}

static void fuzz(const char *name, void (*run)(const uint8_t *, size_t), const uint8_t *seed, size_t n, unsigned rounds) {
    for (size_t cut = 0; cut <= n; cut += (cut < 64 ? 1 : 1 + n / 400)) run(seed, cut);   /* truncated at every short length, then a sample of the rest */
    uint8_t *w = malloc(n + 256);
    for (unsigned r = 0; r < rounds; r++) {
        memcpy(w, seed, n);
        for (unsigned k = 1 + rnd() % 3; k; k--) mutate(w, n);
        run(w, n);
        run(w, rnd() % (n + 1));   /* mutated and cut */
        if (r % 8 == 0) { size_t g = rnd() % 600; for (size_t i = 0; i < g; i++) w[i] = (uint8_t)rnd(); memcpy(w, seed, g < 4 ? g : 4); run(w, g); }   /* garbage behind a real magic */
    }
    free(w);
    printf("  %s: %zu byte seed, %u rounds ok\n", name, n, rounds);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 3) { fprintf(stderr, "usage: loader_fuzz_test <lines image> <story image> [rounds]\n"); return 2; }
    const unsigned rounds = argc > 3 ? (unsigned)atoi(argv[3]) : 4000;
    size_t ln, sn;
    uint8_t *lines = slurp(argv[1], &ln), *story = slurp(argv[2], &sn);
    fuzz("lines (oct_img_open)", run_lines, lines, ln, rounds);
    fuzz("story (ost_open)", run_story, story, sn, rounds);
    uint8_t lang[8192];
    const size_t lnn = lang_seed(lang, 40);
    fuzz("language table (lang_use_blob)", run_lang, lang, lnn, rounds * 2);
    static uint8_t save[SETTINGS_SIZE];
    menu_t m;
    menu_init(&m);
    settings_pack(&m, save);
    fuzz("settings save (settings_apply_saved)", run_settings, save, sizeof(save), rounds * 2);
    for (unsigned b = 0; b < 256; b++) for (size_t i = 0; i < sizeof(save); i += 1) { if (i % 11) continue; uint8_t c[SETTINGS_SIZE]; memcpy(c, save, sizeof c); c[i] = (uint8_t)b; run_settings(c, sizeof c); }
    printf("loader_fuzz_test: ok\n");
    return 0;
}
