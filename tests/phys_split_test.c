/* Host test for src/phys_split.h: exclusive parts (a nested part suspends its caller), the window reset, the PHYSDIAG text. */
#include <stdio.h>
#include <string.h>
#include "phys_split.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    phys_split_t s;
    memset(&s, 0, sizeof(s));
    phys_split_reset(&s, 1000);
    /* a walk step 1000..1300 with a trace nested at 1100..1150 */
    unsigned outer = phys_split_enter(&s, PS_WALK, 1000);
    CHECK(outer == PS_OUT);
    unsigned inner = phys_split_enter(&s, PS_TRACE, 1100);
    CHECK(inner == PS_WALK);
    phys_split_enter(&s, inner, 1150);
    phys_split_enter(&s, outer, 1300);
    CHECK(s.us[PS_WALK] == 250);    /* 100 before the trace, 150 after */
    CHECK(s.us[PS_TRACE] == 50);
    CHECK(s.calls[PS_WALK] == 2);   /* entered, and resumed after the trace */
    CHECK(s.calls[PS_TRACE] == 1);
    CHECK(s.cur == PS_OUT);
    /* a part id out of range is the outside */
    phys_split_enter(&s, PS_PARTS + 3, 1400);
    CHECK(s.cur == PS_OUT);
    /* a reset inside a part keeps the part running and starts the counts afresh */
    phys_split_enter(&s, PS_SIGHT, 2000);
    phys_split_reset(&s, 2010);
    CHECK(s.cur == PS_SIGHT && s.us[PS_WALK] == 0 && s.calls[PS_TRACE] == 0 && s.frames == 0);
    phys_split_enter(&s, PS_OUT, 2030);
    CHECK(s.us[PS_SIGHT] == 20);
    /* n counts entries, a resume after a nested part included (docs/archive/build/PROFILING.md): one walk step with two traces inside = 3 walk, 2 trace */
    {
        phys_split_t e;
        memset(&e, 0, sizeof(e));
        phys_split_reset(&e, 0);
        phys_split_enter(&e, PS_WALK, 10);
        phys_split_enter(&e, PS_TRACE, 20); phys_split_enter(&e, PS_WALK, 30);
        phys_split_enter(&e, PS_TRACE, 40); phys_split_enter(&e, PS_WALK, 50);
        phys_split_enter(&e, PS_OUT, 60);
        CHECK(e.calls[PS_WALK] == 3 && e.calls[PS_TRACE] == 2);
    }
    /* the text: ms per frame and entries per frame, every part named once */
    s.frames = 2;
    s.us[PS_PROBE] = 3000; s.calls[PS_PROBE] = 5;
    char line[256];
    int n = phys_split_format(&s, line, sizeof(line));
    CHECK(n > 0 && (size_t)n < sizeof(line));
    CHECK(strstr(line, "frames 2 ms/frame 1.51:") == line);
    CHECK(strstr(line, " probe 1.50/2.5") != NULL);
    CHECK(strstr(line, " sight 0.01/0.0") != NULL);
    static const char *const names[] = { " plyr ", " dev ", " veh ", " settle ", " walk ", " move ", " probe ", " corpse ", " trace ", " sight " };
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) CHECK(strstr(line, names[i]) != NULL);
    CHECK(strstr(line, " out ") == NULL);
    /* a short buffer is cut, never overrun */
    char small[24];
    memset(small, 'x', sizeof(small));
    phys_split_format(&s, small, 16);
    CHECK(strlen(small) == 15 && small[16] == 'x');
    if (failures) return 1;
    printf("phys_split_test: ok\n");
    return 0;
}
