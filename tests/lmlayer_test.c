/* src/lmlayer.h: the .dlu header, the layer word pair and the frame's vertex reservation (tests/test_lmlayer.py runs it).
 *   lmlayer_test            the unit checks, prints "ok"
 *   lmlayer_test FILE N     reads a .dlu written by convert_bsp.pack_lmuv for N vertices: prints the gain and every uv as floats */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lmlayer.h"

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void putf(uint8_t *p, float v) { memcpy(p, &v, 4); }

static void header_cases(void) {
    uint8_t b[LMLAYER_HEADER + 8];
    float g = 0.0f;
    memcpy(b, "DCLU", 4); put32(b + 4, 1); put32(b + 8, 2); putf(b + 12, 0.8f);
    CHECK(lmlayer_header(b, sizeof(b), 2, &g) && g == 0.8f);
    CHECK(!lmlayer_header(b, sizeof(b) - 1, 2, &g));          /* the table cut short */
    CHECK(!lmlayer_header(b, sizeof(b), 3, &g));              /* another BSP's vertex count */
    CHECK(!lmlayer_header(NULL, sizeof(b), 2, &g));
    CHECK(!lmlayer_header(b, 8, 2, &g));
    put32(b + 4, 2); CHECK(!lmlayer_header(b, sizeof(b), 2, &g)); put32(b + 4, 1);
    b[0] = 'X'; CHECK(!lmlayer_header(b, sizeof(b), 2, &g)); b[0] = 'D';
    putf(b + 12, 1.5f); CHECK(!lmlayer_header(b, sizeof(b), 2, &g));   /* a vertex colour cannot carry it */
    putf(b + 12, 0.0f); CHECK(!lmlayer_header(b, sizeof(b), 2, &g));
    uint32_t nan = 0x7FC00000u; memcpy(b + 12, &nan, 4); CHECK(!lmlayer_header(b, sizeof(b), 2, &g));
    putf(b + 12, 1.0f); CHECK(lmlayer_header(b, sizeof(b), 2, &g) && g == 1.0f);
    put32(b + 8, 0xFFFFFFF0u); CHECK(!lmlayer_header(b, sizeof(b), 0xFFFFFFF0u, &g));   /* count x 4 would wrap */
}

static void layer_cases(void) {
    uint32_t tag = 0;
    int page = -1;
    CHECK(lmlayer_of(3326u | 6u << 16, LMLAYER_FLAG | 0u, &tag, &page) && tag == 3326 && page == 6);
    CHECK(!lmlayer_of(3326u, 0u, &tag, &page));                         /* a real detail map */
    CHECK(!lmlayer_of(3326u, 0x80000000u, &tag, &page));                /* the native bump layer */
    CHECK(!lmlayer_of(0xFFFFFFFFu, LMLAYER_FLAG, &tag, &page));         /* none */
    CHECK(lmlayer_uv(0) == 0.0f && lmlayer_uv(65535) == 1.0f);
}

static void budget_cases(void) {
    uint32_t r = 0;
    CHECK(lmlayer_chunk_cost(80) == 80 + 10 + 8);
    CHECK(lmlayer_reserve(&r, 200, 80) && r == 98);
    CHECK(lmlayer_reserve(&r, 200, 80) && r == 196);
    CHECK(!lmlayer_reserve(&r, 200, 80) && r == 196);   /* past the budget: the chunk keeps its baked colour */
    CHECK(!lmlayer_reserve(&r, 200, 0) && r == 196);   /* an empty chunk's 8 do not fit either (196 + 8 > 200) */
    r = 0;
    CHECK(!lmlayer_reserve(&r, 100, 0xFFFFFFF0u));      /* one huge chunk never wraps the sum */
    CHECK(r == 0);
    r = LMLAYER_VERTEX_BUDGET - 10;
    CHECK(!lmlayer_reserve(&r, LMLAYER_VERTEX_BUDGET, 4));
}

int main(int argc, char **argv) {
    if (argc == 3) {
        FILE *f = fopen(argv[1], "rb");
        if (!f) return 2;
        static uint8_t buf[1 << 20];
        size_t n = fread(buf, 1, sizeof(buf), f);
        fclose(f);
        float g;
        uint32_t count = (uint32_t)strtoul(argv[2], NULL, 10);
        if (!lmlayer_header(buf, (uint32_t)n, count, &g)) { printf("refused\n"); return 0; }
        printf("gain %.6f\n", (double)g);
        for (uint32_t i = 0; i < count; i++) {
            uint16_t u, v;
            memcpy(&u, buf + LMLAYER_HEADER + i * 4, 2);
            memcpy(&v, buf + LMLAYER_HEADER + i * 4 + 2, 2);
            printf("%.6f %.6f\n", (double)lmlayer_uv(u), (double)lmlayer_uv(v));
        }
        return 0;
    }
    header_cases();
    layer_cases();
    budget_cases();
    if (!failures) printf("ok\n");
    return failures ? 1 : 0;
}
