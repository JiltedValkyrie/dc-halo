/* The console list's hosting / protocol fields (11th to 13th) and the report's histograms (XPKINDS): src/net/crossplay_warthog.c fed whole and in single bytes. */
#include "crossplay_warthog.h"
#include "crossplay_limits.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static const char HEX64[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

static void line(char *out, size_t cap, unsigned i, unsigned version, const char *tail) {
    char inv[65];
    memcpy(inv, HEX64, 64); inv[0] = "0123456789abcdef"[i & 15]; inv[1] = "0123456789abcdef"[(i >> 4) & 15]; inv[64] = 0;
    snprintf(out, cap, "%s\tGame %u\tbloodgulch\t2\tSlayer\t1\t8\t%u\teu\topen%s\n", inv, i, version, tail);
}

static int run(const char *body, size_t step, crossplay_warthog_t *w, crossplay_row_t *rows, unsigned cap) {
    crossplay_warthog_init(w, rows, cap, 1, crossplay_limits());
    for (size_t at = 0; at < strlen(body); at += step) {
        const size_t n = strlen(body) - at < step ? strlen(body) - at : step;
        if (crossplay_warthog_feed(w, body + at, n) != CP_OK) return -1;
    }
    return crossplay_warthog_finish(w);
}

int main(void) {
    static crossplay_row_t rows[64];
    static crossplay_warthog_t w;
    char body[8192], one[256];
    body[0] = 0;
    strcat(body, "warthog-list 1 8\n");
    line(one, sizeof one, 1, 42, "\tpc_linux\tofficial\tdelta"); strcat(body, one);
    line(one, sizeof one, 2, 42, "\tpc_linux\tplayer\tdelta"); strcat(body, one);
    line(one, sizeof one, 3, 41, "\txbox\tdedicated\topence"); strcat(body, one);
    line(one, sizeof one, 4, 40, "\tpc_linux\tplayer\tdelta"); strcat(body, one);
    line(one, sizeof one, 5, 40, ""); strcat(body, one);                                   /* an older service: ten fields, no hosting */
    line(one, sizeof one, 6, 0, "\tpc_linux\tsomething-else-long\tmystery"); strcat(body, one);   /* a word past any known one: other */
    line(one, sizeof one, 7, 16, "\t\t\t"); strcat(body, one);                             /* empty fields: none */
    line(one, sizeof one, 8, 42, "\tpc_linux\tofficial\tdelta\tmore\tfields"); strcat(body, one);   /* fields after the 13th are read past */
    strcat(body, "end\n");
    const size_t steps[] = { 1, 7, 1000 };
    for (unsigned k = 0; k < 3; k++) {
        memset(&w, 0, sizeof w); memset(rows, 0, sizeof rows);
        CHECK(run(body, steps[k], &w, rows, 64) == CP_OK);
        CHECK(w.c.lines == 8 && w.c.malformed == 0);
        CHECK(w.c.count == 8);
        /* versions by value, first seen first */
        CHECK(w.c.version_value[0] == 42 && w.c.version_count[0] == 3);
        CHECK(w.c.version_value[1] == 41 && w.c.version_count[1] == 1);
        CHECK(w.c.version_value[2] == 40 && w.c.version_count[2] == 2);
        CHECK(w.c.version_value[3] == 0 && w.c.version_count[3] == 1);
        CHECK(w.c.version_value[4] == 16 && w.c.version_count[4] == 1);
        CHECK(w.c.version_count[5] == 0 && w.c.version_other == 0);
        /* hosting: official 2, dedicated 1, player 2, other 1, none 2 (the ten-field line and the empty field) */
        CHECK(w.c.hosting[CP_HOST_OFFICIAL] == 2 && w.c.hosting[CP_HOST_DEDICATED] == 1 && w.c.hosting[CP_HOST_PLAYER] == 2);
        CHECK(w.c.hosting[CP_HOST_OTHER] == 1 && w.c.hosting[CP_HOST_NONE] == 2);
        CHECK(w.c.protocol[CP_PROTO_DELTA] == 4 && w.c.protocol[CP_PROTO_OPENCE] == 1 && w.c.protocol[CP_PROTO_OTHER] == 1 && w.c.protocol[CP_PROTO_NONE] == 2);
        /* the kept rows carry them */
        CHECK(rows[0].hosting == CP_HOST_OFFICIAL && rows[0].protocol == CP_PROTO_DELTA);
        CHECK(rows[2].hosting == CP_HOST_DEDICATED && rows[2].protocol == CP_PROTO_OPENCE);
        CHECK(rows[4].hosting == CP_HOST_NONE && rows[4].protocol == CP_PROTO_NONE);
        CHECK(rows[5].hosting == CP_HOST_OTHER && rows[5].protocol == CP_PROTO_OTHER);
        CHECK(rows[7].hosting == CP_HOST_OFFICIAL);
        /* the state word and the judging are the old ones (open, version 42, bloodgulch, Slayer, 1 of 8) */
        CHECK(rows[0].reason == CP_REASON_CANDIDATE || rows[0].reason == CP_REASON_ROUTE);
        CHECK(rows[3].reason == CP_REASON_VERSION || rows[3].reason == CP_REASON_CANDIDATE || rows[3].reason == CP_REASON_ROUTE);   /* 40: spec range is not this change */
    }
    /* more than CP_VERSION_HIST distinct versions: the rest are counted in version_other */
    {
        char many[8192]; many[0] = 0;
        strcat(many, "warthog-list 1 10\n");
        for (unsigned i = 0; i < 10; i++) { line(one, sizeof one, i + 20, 100 + i, ""); strcat(many, one); }
        strcat(many, "end\n");
        memset(&w, 0, sizeof w); memset(rows, 0, sizeof rows);
        CHECK(run(many, 13, &w, rows, 64) == CP_OK);
        CHECK(w.c.version_count[CP_VERSION_HIST - 1] == 1 && w.c.version_other == 2);
    }
    /* a line with a bad required field is malformed and not counted */
    {
        const char *bad = "warthog-list 1 1\nnot-an-invite\tx\tbloodgulch\t2\tSlayer\t1\t8\t42\teu\topen\tpc\tofficial\tdelta\nend\n";
        memset(&w, 0, sizeof w); memset(rows, 0, sizeof rows);
        run(bad, 1000, &w, rows, 64);
        CHECK(w.c.malformed == 1 && w.c.hosting[CP_HOST_OFFICIAL] == 0 && w.c.version_count[0] == 0);
    }
    CHECK(strcmp(crossplay_host_name(CP_HOST_PLAYER), "player") == 0 && strcmp(crossplay_host_name(99), "other") == 0);
    CHECK(strcmp(crossplay_proto_name(CP_PROTO_OPENCE), "opence") == 0 && strcmp(crossplay_proto_name(99), "other") == 0);
    printf("crossplay_kinds: %d failures\n", failures);
    return failures != 0;
}
