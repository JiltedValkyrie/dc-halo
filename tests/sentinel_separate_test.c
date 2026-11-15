/* #387 host test of src/sentinel_separate.h: the 32 sentinel starting locations of c40's encounter e59_b (scenario read, tools/assets halotags) kept apart by the pair rule level.c
 * firefight_separate uses. Prints the frames until nothing overlaps, the worst frame time and the sweeps a frame; exit 1 on a failed check. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sentinel_separate.h"

#define N 32
#define R 0.38f
static const float start[N][3] = {
    { 200.1618f, -262.8517f, -12.9725f },
    { 200.1386f, -263.1924f, -13.0123f },
    { 200.1378f, -263.4741f, -13.0137f },
    { 200.1260f, -263.7962f, -13.0346f },
    { 200.1583f, -264.0787f, -12.9786f },
    { 200.1627f, -264.4115f, -12.9705f },
    { 200.1729f, -264.6942f, -12.9533f },
    { 200.1734f, -264.9992f, -12.9524f },
    { 200.1608f, -265.2739f, -12.9738f },
    { 200.1734f, -265.5738f, -12.9520f },
    { 200.1809f, -265.8211f, -12.9395f },
    { 200.1850f, -266.1096f, -12.9324f },
    { 200.1706f, -266.3739f, -12.9569f },
    { 200.1656f, -266.6721f, -12.9661f },
    { 200.1638f, -266.9386f, -12.9691f },
    { 200.1663f, -267.2305f, -12.9644f },
    { 200.1656f, -267.5409f, -12.9661f },
    { 200.1037f, -267.8226f, -12.9509f },
    { 214.8652f, -267.7960f, -11.9812f },
    { 214.8293f, -267.3318f, -12.0097f },
    { 214.8206f, -267.0311f, -11.9945f },
    { 214.8223f, -266.6891f, -11.9969f },
    { 214.8362f, -266.4338f, -12.0211f },
    { 214.8497f, -266.1778f, -12.0450f },
    { 214.8265f, -265.8703f, -12.0048f },
    { 214.8347f, -265.5684f, -12.0191f },
    { 214.8215f, -265.2685f, -11.9956f },
    { 214.8166f, -264.9193f, -11.9877f },
    { 214.8193f, -264.5348f, -11.9919f },
    { 214.8163f, -264.2505f, -11.9866f },
    { 214.8243f, -263.9767f, -12.0010f },
    { 214.8320f, -263.6585f, -12.0139f }
};

static unsigned overlaps(const float p[N][3]) {
    unsigned n = 0;
    for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) { float o[3]; if (sensep_pair(p[i], R, p[j], R, (unsigned)(i * 7 + j), o)) n++; }
    return n;
}

int main(void) {
    float p[N][3]; memcpy(p, start, sizeof p);
    const unsigned first = overlaps(p);
    int fails = 0;
    unsigned frame = 0, worst_sweeps = 0;
    double total_us = 0, worst_us = 0;
    while (overlaps(p) && frame < 4000) {
        float push[N][3]; memset(push, 0, sizeof push);
        const clock_t t0 = clock();
        for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) {
            float o[3];
            if (!sensep_pair(p[i], R, p[j], R, (unsigned)(i * 7 + j), o)) continue;
            for (int c = 0; c < 3; c++) { push[i][c] += o[c]; push[j][c] -= o[c]; }
        }
        unsigned sweeps = SENSEP_SWEEPS, moved = 0;
        for (int i = 0; i < N; i++) {
            if (push[i][0] == 0.0f && push[i][1] == 0.0f && push[i][2] == 0.0f) continue;
            if (!sweeps) continue;
            sweeps--; moved++;
            sensep_cap(push[i]);
            for (int c = 0; c < 3; c++) p[i][c] += push[i][c];
        }
        const double us = (double)(clock() - t0) * 1.0e6 / CLOCKS_PER_SEC;
        total_us += us; if (us > worst_us) worst_us = us;
        if (moved > worst_sweeps) worst_sweeps = moved;
        frame++;
    }
    printf("e59_b: %u sentinels, %u overlapping pairs at the start\n", N, first);
    printf("separated in %u frames (%.1f s at 30 Hz), %u overlaps left; host pair+push %.2f us a frame mean, %.2f us worst, %u sweeps worst (cap %u)\n",
           frame, frame / 30.0, overlaps(p), frame ? total_us / frame : 0.0, worst_us, worst_sweeps, SENSEP_SWEEPS);
    {   /* the cost: the pair pass over the 32 sentinels at the start (57 overlapping pairs, the worst frame), repeated for a clock that can read it */
        float push[N][3]; volatile float sink = 0.0f;
        const int reps = 200000;
        const clock_t t0 = clock();
        for (int r = 0; r < reps; r++) {
            memset(push, 0, sizeof push);
            for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) {
                float o[3];
                if (!sensep_pair(start[i], R, start[j], R, (unsigned)(i * 7 + j), o)) continue;
                for (int c = 0; c < 3; c++) { push[i][c] += o[c]; push[j][c] -= o[c]; }
            }
            sink += push[0][0];
        }
        const double us = (double)(clock() - t0) * 1.0e6 / CLOCKS_PER_SEC / reps + 0.0 * sink;
        printf("worst frame (all 32 at the start, 496 pair tests, 57 pushes): host %.3f us; the sweeps (coll_trace) come on top\n", us);
    }
    if (first == 0) { printf("FAIL: the start has no overlap\n"); fails++; }
    if (overlaps(p)) { printf("FAIL: %u pairs still overlap\n", overlaps(p)); fails++; }
    {   /* two bodies on one spot get a repeatable direction */
        float a[3] = { 1, 2, 3 }, b[3] = { 1, 2, 3 }, o1[3], o2[3];
        if (!sensep_pair(a, R, b, R, 5, o1) || !sensep_pair(a, R, b, R, 5, o2) || memcmp(o1, o2, sizeof o1)) { printf("FAIL: one-spot direction\n"); fails++; }
    }
    {   /* apart: no push; the push goes away from the other sphere, in 3D */
        float a[3] = { 0, 0, 0 }, b[3] = { 0.8f, 0, 0 }, o[3];
        if (sensep_pair(a, R, b, R, 1, o)) { printf("FAIL: 0.8 apart is no overlap\n"); fails++; }
        float c[3] = { 0.5f, 0, 0.2f };
        if (!sensep_pair(a, R, c, R, 1, o) || o[0] >= 0.0f || o[2] >= 0.0f) { printf("FAIL: the push goes away from the other sphere in 3D\n"); fails++; }
    }
    printf("%d fails\n", fails);
    return fails ? 1 : 0;
}
