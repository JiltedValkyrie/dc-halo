/* F-VMU-LOADOUT: the LOADOUT picture against Gouache's final coordinates (docs/archive/ui/VMU_LOADOUT.md). Run by tests/test_vmu_loadout.py.
 * argv[1] (optional): a folder; every state is also written there as <state>.pgm (48 x 32, the renders she judges). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vmu_loadout.h"

static int px(const uint8_t *b, int x, int y) { return (b[y * (VMU_LCD_W / 8) + (x >> 3)] >> (7 - (x & 7))) & 1; }

static void dump(const char *dir, const char *name, const uint8_t *b) {
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.pgm", dir, name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P5\n%d %d\n255\n", VMU_LCD_W, VMU_LCD_H);
    for (int y = 0; y < VMU_LCD_H; y++)
        for (int x = 0; x < VMU_LCD_W; x++) fputc(px(b, x, y) ? 0 : 255, f);   /* ink dark on a light LCD */
    fclose(f);
}

static void draw(const vmu_loadout_t *l, uint8_t *b, const char *dir, const char *name) {
    memset(b, 0, VMU_LCD_BYTES);
    vmu_loadout_render(l, b);
    dump(dir, name, b);
    for (int y = 0; y < VMU_LCD_H; y++)   /* one dot of padding all round: content x 1..46, y 1..30 */
        for (int x = 0; x < VMU_LCD_W; x++)
            if (x == 0 || x == VMU_LCD_W - 1 || y == 0 || y == VMU_LCD_H - 1) assert(!px(b, x, y));
}

static vmu_loadout_t gun(int held, int hn, int hw, int other, int on, int ow, int frag, int plasma, int type) {
    vmu_loadout_t l;
    memset(&l, 0, sizeof(l));
    l.valid = 1;
    l.kind[0] = (int8_t)held; l.count[0] = (int16_t)hn; l.width[0] = (uint8_t)hw;
    l.kind[1] = (int8_t)other; l.count[1] = (int16_t)on; l.width[1] = (uint8_t)ow;
    l.frag = (uint8_t)frag; l.plasma = (uint8_t)plasma; l.grenade_type = (uint8_t)type;
    return l;
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : NULL;
    uint8_t b[VMU_LCD_BYTES];
    _Static_assert(sizeof(vmu_loadout_t) == 12, "no padding: the LCD compares the struct whole");

    /* her mock: AR 459 held, SPNKR 08 stowed, FG-3 PG-4 with frags active */
    vmu_loadout_t l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 4, 0);
    draw(&l, b, dir, "full");
    assert(px(b, 1, 1) && px(b, 46, 1) && px(b, 1, 7) && px(b, 46, 7));     /* the held bar x 1..46, y 1..7 */
    assert(!px(b, 1, 8) && !px(b, 47, 4));
    assert(px(b, 1, 2) && !px(b, 2, 2));                                      /* 'A' at x 1: its top middle dot cut out of the bar */
    assert(!px(b, 44, 2) && !px(b, 46, 2) && px(b, 43, 2));                  /* '9' ends at x 46 (459 starts at x 36), cut out; the gap before it is bar */
    assert(px(b, 35, 2));                                                     /* bar between the parts */
    assert(px(b, 1, 10) && px(b, 3, 10));                                     /* 'S' of SPNKR at x 1, y 10, plain */
    assert(px(b, 44, 10) && px(b, 46, 10) && !px(b, 39, 10));                /* "08" right aligned: '8' x 44..46 */
    for (int y = 16; y <= 23; y++) for (int x = 0; x < VMU_LCD_W; x++) assert(!px(b, x, y));   /* line 3 blank */
    assert(px(b, 1, 24) && px(b, 17, 30) && !px(b, 18, 24) && !px(b, 0, 24));   /* the active FG cell x 1..17, y 24..30 */
    assert(!px(b, 2, 25) && px(b, 1, 25));                                    /* 'F' at x 2, y 25, cut out */
    assert(!px(b, 30, 24) && px(b, 31, 25) && px(b, 33, 25));                 /* PG plain at x 31 */

    /* plasma active: its cell inverse, frags plain */
    l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 4, 1);
    draw(&l, b, dir, "plasma_active");
    assert(px(b, 30, 24) && px(b, 46, 30) && !px(b, 29, 24) && !px(b, 31, 25) && px(b, 2, 25) && !px(b, 1, 24));
    /* the active type empty: no cell inverse */
    l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 0, 1);
    draw(&l, b, dir, "empty_active");
    assert(!px(b, 30, 24) && !px(b, 1, 24) && px(b, 31, 25));

    /* #473: the skull grenade mode (grenade_type bit 1): the frag cell reads SK-n, nothing else moves; plasma active ignores it */
    {
        uint8_t fgb[VMU_LCD_BYTES], skb[VMU_LCD_BYTES];
        l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 4, 0);
        draw(&l, fgb, dir, "frag_active");
        l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 4, 2);
        draw(&l, skb, dir, "skull_active");
        int differ_in = 0, differ_out = 0;
        for (int y = 0; y < VMU_LCD_H; y++) for (int x = 0; x < VMU_LCD_W; x++)
            if (px(fgb, x, y) != px(skb, x, y)) { if (x >= 1 && x <= 17 && y >= 24 && y <= 30) differ_in++; else differ_out++; }
        assert(differ_in > 0 && differ_out == 0);                                  /* only the FG cell changes: F becomes S, G becomes K */
        assert(px(skb, 1, 24) && px(skb, 17, 30) && !px(skb, 18, 24));            /* the cell is still the inverse active one */
        l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 4, 3);
        draw(&l, skb, dir, "plasma_active_skull_bit");
        l = gun(WPN_RIFLE, 459, 3, WPN_ROCKET, 8, 2, 3, 4, 1);
        draw(&l, fgb, dir, "plasma_active");
        assert(memcmp(fgb, skb, VMU_LCD_BYTES) != 0);                              /* plasma active with the bit set: the frag cell still reads SK, plain */
    }

    /* energy: battery %, right aligned */
    l = gun(WPN_PLASMA_RIFLE, 87, 0, WPN_PLASMA_PISTOL, 100, 0, 0, 2, 0);
    draw(&l, b, dir, "energy");
    assert(px(b, 46, 10) && px(b, 44, 10) && !px(b, 45, 10));                 /* '%' ends x 46: row 0 = 1 0 1 */
    assert(!px(b, 32, 10) && px(b, 33, 10));                                  /* "100%" starts at x 32 (the 1 is a middle dot) */
    /* empty magazine and reserve: the zeros stay (the column never moves) */
    l = gun(WPN_PISTOL, 0, 3, -1, 0, 0, 0, 0, 0);
    draw(&l, b, dir, "empty");
    assert(!px(b, 36, 2) && !px(b, 46, 2));                                   /* "000" from x 36, cut out of the bar */
    for (int y = 9; y <= 15; y++) for (int x = 0; x < VMU_LCD_W; x++) assert(!px(b, x, y));   /* one weapon: line 2 blank */
    /* nothing in hand (a vehicle seat, a scripted camera): lines 1-2 blank, grenades stay */
    l = gun(-1, 0, 0, -1, 0, 0, 2, 1, 0);
    draw(&l, b, dir, "vehicle");
    for (int y = 0; y <= 23; y++) for (int x = 0; x < VMU_LCD_W; x++) assert(!px(b, x, y));
    assert(px(b, 1, 24));
    /* no player: LOADOUT centred at y 14 */
    memset(&l, 0, sizeof(l));
    draw(&l, b, dir, "nothing");
    assert(px(b, 10, 14) && px(b, 36, 14) && !px(b, 9, 14) && !px(b, 37, 14));   /* 27 px wide, x 10..36 */
    /* the longest parts: PISTL 096 (19 px + 11 px) keep a gap */
    l = gun(WPN_PISTOL, 96, 3, WPN_NEEDLER, 60, 3, 4, 4, 0);
    draw(&l, b, dir, "long");
    for (int x = 20; x <= 35; x++) assert(px(b, x, 4));                       /* bar only between PISTL and 096 */
    printf("vmu_loadout_test: ok\n");
    return 0;
}
