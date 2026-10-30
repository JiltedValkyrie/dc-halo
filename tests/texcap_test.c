#include "texcap.h"
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* The sizes convert_bitmaps.py writes: VQ = 2048 + indices of every level smallest first (1 byte at 1x1), raw = 6 + 2 * texels. */
static uint32_t vq_size(unsigned side) { uint32_t n = 2048; for (unsigned s = side; s; s >>= 1) n += s >= 2 ? (s / 2) * (s / 2) : 1; return n; }
static uint32_t raw_size(unsigned side) { uint32_t n = 6; for (unsigned s = side; s; s >>= 1) n += 2 * s * s; return n; }
static unsigned levels(unsigned side) { unsigned n = 0; for (unsigned s = side; s; s >>= 1) n++; return n; }

typedef struct { uint32_t size; uint16_t side, height; uint8_t flags, mips, dropped; } tex_t;
static tex_t make(unsigned side, uint8_t flags, uint16_t height) {
    tex_t t = { (flags & 2) ? vq_size(side) : raw_size(side), (uint16_t)side, height, flags, (uint8_t)levels(side), 0 };
    return t;
}
static unsigned drop(tex_t *t) { return texcap_drop(&t->size, &t->side, &t->mips, &t->dropped, t->flags, t->height, TEXCAP_SIDE); }

int main(void) {
    /* VQ 256 with a chain: one top mip goes, the result is exactly the 128 chain */
    tex_t t = make(256, 1 | 2 | 4, 0);
    CHECK(drop(&t) == 1);
    CHECK(t.side == 128 && t.mips == 8 && t.dropped == 1 && t.size == vq_size(128));
    CHECK(drop(&t) == 0);   /* already at the cap */
    /* VQ 512 (a vehicle size, if it ever reached the cap): two levels */
    t = make(512, 1 | 2 | 4, 0);
    CHECK(drop(&t) == 2 && t.side == 128 && t.size == vq_size(128) && t.mips == 8 && t.dropped == 2);
    /* raw twiddled 256 chain */
    t = make(256, 1 | 4, 0);
    CHECK(drop(&t) == 1 && t.side == 128 && t.size == raw_size(128) && t.mips == 8);
    /* 128 and smaller: untouched */
    t = make(128, 1 | 2 | 4, 0);
    CHECK(drop(&t) == 0 && t.side == 128 && t.size == vq_size(128) && t.dropped == 0);
    /* no mip chain (interface 256): left as baked */
    t = make(256, 1, 0);
    t.mips = 1;
    uint32_t baked = t.size;
    CHECK(drop(&t) == 0 && t.side == 256 && t.size == baked && t.dropped == 0);
    /* a rectangle (sky cloud 1024x128) is never halved */
    t = make(1024, 1 | 2, 128);
    t.mips = 1;
    CHECK(drop(&t) == 0 && t.side == 1024);
    /* a corrupt size smaller than the top level is not trimmed to nothing */
    t = make(256, 1 | 2 | 4, 0);
    t.size = 100;
    CHECK(drop(&t) == 0 && t.size == 100 && t.side == 256);
    /* round trip restores the baked geometry for every chain */
    for (unsigned side = 8; side <= 512; side *= 2)
        for (unsigned vq = 0; vq < 2; vq++) {
            tex_t a = make(side, (uint8_t)(1 | 4 | (vq ? 2 : 0)), 0), b = a;
            drop(&b);
            texcap_restore(&b.size, &b.side, &b.mips, &b.dropped, b.flags);
            CHECK(a.size == b.size && a.side == b.side && a.mips == b.mips && b.dropped == 0);
        }
    /* prepare: wanted caps, not wanted restores (a level reload with another preset) */
    t = make(256, 1 | 2 | 4, 0);
    texcap_prepare(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 1);
    CHECK(t.side == 128 && t.size == vq_size(128));
    texcap_prepare(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 1);   /* twice: no double drop */
    CHECK(t.side == 128 && t.dropped == 1);
    texcap_prepare(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 0);
    CHECK(t.side == 256 && t.size == vq_size(256) && t.mips == 9 && t.dropped == 0);
    /* policy: performance only, actors and landscape only */
    CHECK(texcap_wanted(1, TEXCAP_SCOPE_ACTOR));
    CHECK(texcap_wanted(1, TEXCAP_SCOPE_LANDSCAPE));
    CHECK(!texcap_wanted(1, TEXCAP_SCOPE_NONE));   /* skies, space, vehicles, weapons, scenery, effects, HUD */
    CHECK(!texcap_wanted(0, TEXCAP_SCOPE_ACTOR));
    CHECK(!texcap_wanted(0, TEXCAP_SCOPE_LANDSCAPE));
    /* the global maximum: a 512 square is 256 whatever the scope, 256 and smaller stay, rectangles are left */
    CHECK(texcap_limit(0, TEXCAP_SCOPE_NONE) == 256 && texcap_limit(1, TEXCAP_SCOPE_NONE) == 256);
    CHECK(texcap_limit(0, TEXCAP_SCOPE_ACTOR) == 256 && texcap_limit(1, TEXCAP_SCOPE_ACTOR) == 128 && texcap_limit(1, TEXCAP_SCOPE_LANDSCAPE) == 128);
    t = make(512, 1 | 2 | 4, 0);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 256);
    CHECK(t.side == 256 && t.size == vq_size(256) && t.mips == 9 && t.dropped == 1);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 128);   /* Performance after Balanced: restore, then drop twice */
    CHECK(t.side == 128 && t.dropped == 2);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 256);   /* and back: no stacking */
    CHECK(t.side == 256 && t.size == vq_size(256) && t.dropped == 1);
    t = make(256, 1 | 2 | 4, 0);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 256);
    CHECK(t.side == 256 && t.dropped == 0 && t.size == vq_size(256));
    t = make(512, 1 | 2, 256);   /* a 512x256 sky strip: no chain, never halved */
    t.mips = 1;
    uint32_t strip = t.size;
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, 256);
    CHECK(t.side == 512 && t.size == strip && t.dropped == 0);
    /* VRAM accounting: the uploaded size is what shrinks (256 VQ chain ~ 22 KB, 128 ~ 6 KB) */
    CHECK(vq_size(256) - vq_size(128) == 128 * 128);   /* the 16 KB top level */
    /* HIRES512 (her picks 2026-10-29): a 512 VQ chain flagged KEEP512 passes the global 256 maximum, the Performance cap still halves it twice */
    t = make(512, 7 | TEXCAP_F_KEEP512, 0);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, texcap_limit(0, TEXCAP_SCOPE_NONE));
    CHECK(t.side == 512 && t.size == vq_size(512) && t.dropped == 0);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, texcap_limit(1, TEXCAP_SCOPE_ACTOR));
    CHECK(t.side == 128 && t.size == vq_size(128) && t.dropped == 2);
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, texcap_limit(0, TEXCAP_SCOPE_ACTOR));
    CHECK(t.side == 512 && t.dropped == 0);   /* restored when the preset changes back */
    t = make(512, 7, 0);   /* the same chain without the flag: dropped to 256 as before */
    texcap_prepare_limit(&t.size, &t.side, &t.mips, &t.dropped, t.flags, t.height, texcap_limit(0, TEXCAP_SCOPE_NONE));
    CHECK(t.side == 256 && t.dropped == 1);
    CHECK(vq_size(512) == 89430 && vq_size(256) == 23894 && vq_size(128) == 7510);   /* the bitmaps.json bytes */
    if (!fails) printf("texcap_test: ok\n");
    return fails != 0;
}
