/* Host driver for src/objfunc.c (tests/test_objfunc.py). Commands on stdin, one per line, one result line each:
 *   P type t                  -> objfunc_periodic
 *   T type v                  -> objfunc_transition
 *   C index ticks a b c d     -> objfunc_compute with the record file given on the command line (count = file size / 64), prints
 *                                out0..out3 and the active mask; the state carries over between C lines (the additive flag) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "objfunc.h"

int main(int argc, char **argv) {
    objfunc_def_t defs[OBJFUNC_MAX];
    int count = 0;
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        if (!f) return 2;
        uint8_t rec[OBJFUNC_RECORD_BYTES];
        while (count < OBJFUNC_MAX && fread(rec, 1, sizeof(rec), f) == sizeof(rec)) objfunc_def_read(rec, &defs[count++]);
        fclose(f);
    }
    objfunc_state_t st;
    memset(&st, 0, sizeof(st));
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        int type;
        float x;
        unsigned index, ticks;
        float in[4];
        if (sscanf(line, "P %d %f", &type, &x) == 2) printf("%.9g\n", objfunc_periodic(type, x));
        else if (sscanf(line, "T %d %f", &type, &x) == 2) printf("%.9g\n", objfunc_transition(type, x));
        else if (sscanf(line, "C %u %u %f %f %f %f", &index, &ticks, &in[0], &in[1], &in[2], &in[3]) == 6) {
            objfunc_compute(defs, count, index, ticks, in, &st);
            printf("%.9g %.9g %.9g %.9g %u\n", st.out[0], st.out[1], st.out[2], st.out[3], (unsigned)st.active);
        } else printf("?\n");
    }
    return 0;
}
