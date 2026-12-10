/* Host checks for the public list reader. All rows synthetic. With a file
 * argument it prints reason counts for a captured list and checks nothing else. */
#include "net/crossplay_catalog.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define CROSSPLAY_ROWS 16
static crossplay_catalog_t c;
static crossplay_row_t store[CROSSPLAY_ROWS];
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)
#define INV_A "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define INV_B "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
#define INV_C "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc"
/* 24 field tail after hosting: protocol machines gametype caps title pack tag playlist label */
#define OLD8(inv,map,eng,pl,max,open,ver) inv "\tHost\t" map "\t" eng "\t" pl "\t" max "\t" open "\t" ver "\n"

static const crossplay_limits_t *limits; /* NULL: the table in force */
static crossplay_limits_t no_dedicated;  /* the table in force, dedicated servers refused */
static int parse(const char *s, int route) {
    crossplay_catalog_init(&c, store, CROSSPLAY_ROWS, route, limits ? limits : crossplay_limits());
    crossplay_catalog_feed(&c, s, strlen(s));
    return crossplay_catalog_finish(&c);
}
static int one(const char *s, int route) {
    CHECK(parse(s, route) == CP_OK);
    CHECK(c.count == 1);
    return c.count ? c.rows[0].reason : -1;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        static char buf[CROSSPLAY_BODY_MAX + 1];
        FILE *f = fopen(argv[1], "rb");
        if (!f) return 2;
        size_t n = fread(buf, 1, sizeof buf, f);
        fclose(f);
        crossplay_catalog_init(&c, store, CROSSPLAY_ROWS, 1, crossplay_limits());
        crossplay_catalog_feed(&c, buf, n);
        printf("finish=%d bytes=%u lines=%u malformed=%u dup=%u overflow=%u kept=%u\n",
               crossplay_catalog_finish(&c), (unsigned)c.body_bytes, c.lines, c.malformed, c.duplicates, c.overflow, c.count);
        for (int i = 0; i < CP_REASON_COUNT; i++) printf("reason[%d]=%u\n", i, c.reasons[i]);
        printf("sizeof=%u\n", (unsigned)sizeof c);
        return 0;
    }
    /* Older 8 field list is valid; fits, so only the route is missing. */
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "1", "2", "1", "42"), 0) == CP_REASON_ROUTE);
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "1", "2", "1", "42"), 1) == CP_REASON_CANDIDATE);
    /* Path form map compares and displays as its leaf; a pack map does not. */
    CHECK(one(OLD8(INV_A, "levels\\test\\bloodgulch\\bloodgulch", "2", "0", "2", "1", "42"), 1) == CP_REASON_CANDIDATE);
    CHECK(!strcmp(c.rows[0].map, "bloodgulch"));
    CHECK(one(OLD8(INV_A, "bloodgulch@ce", "2", "0", "2", "1", "42"), 1) == CP_REASON_MAP);
    CHECK(one(OLD8(INV_A, "levels\\test\\BloodGulch\\BloodGulch", "2", "0", "2", "1", "42"), 1) == CP_REASON_CANDIDATE);   /* servers differ in case */
    CHECK(one(OLD8(INV_A, "levels\\test\\bloodgulch\\bloodgulch@ce", "2", "0", "2", "1", "42"), 1) == CP_REASON_MAP);   /* variants: the whole last part must match */
    CHECK(one(OLD8(INV_A, "bloodgulch_all_vehicles", "2", "0", "2", "1", "42"), 1) == CP_REASON_MAP);
    CHECK(one(OLD8(INV_A, "sidewinder-ce", "2", "0", "2", "1", "42"), 1) == CP_REASON_MAP);
    CHECK(one(OLD8(INV_A, "hangemhigh@cex", "2", "0", "2", "1", "42"), 1) == CP_REASON_MAP);
    /* Each refusal is distinct. */
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "0", "2", "0", "42"), 1) == CP_REASON_CLOSED);
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "0", "2", "1", "32"), 1) == CP_REASON_VERSION);
    /* Network 41 (stock OpenCE): the same profile is a candidate on broadband, refused on a modem (42 only). */
    CHECK(crossplay_limits()->broadband_version == 41);
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "2", "1", "41"), 1) == CP_REASON_CANDIDATE);
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "4", "1", "41"), 1) == CP_REASON_CANDIDATE); /* the public 2v2 rows: within the broadband cap */
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "16", "1", "41"), 1) == CP_REASON_CANDIDATE && crossplay_limits()->max_capacity == 16);   /* 16 since 2026-11-19 (EXPERIMENTAL past 8) */
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "17", "1", "41"), 1) == CP_REASON_CAPACITY);
    CHECK(one(OLD8(INV_A, "hangemhigh", "1", "0", "2", "1", "41"), 1) == CP_REASON_CANDIDATE);   /* every mode is listed (#538) */
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "2", "1", "40"), 1) == CP_REASON_VERSION);
    /* Chupathingy Delta 42 / 43 / 44: candidates on broadband (42 on a modem too: the DCE fork's number), 45 and 40 not; a modem joins 42 only */
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "2", "1", "43"), 1) == CP_REASON_CANDIDATE);
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "2", "1", "44"), 1) == CP_REASON_CANDIDATE);
    CHECK(one(OLD8(INV_A, "hangemhigh", "2", "0", "2", "1", "45"), 1) == CP_REASON_VERSION);
    crossplay_catalog_init(&c, store, CROSSPLAY_ROWS, 1, crossplay_limits()); crossplay_catalog_set_modem(&c, 1);
    { static const char row[] = OLD8(INV_A, "hangemhigh", "2", "0", "2", "1", "41");
      crossplay_catalog_feed(&c, row, sizeof row - 1); CHECK(crossplay_catalog_finish(&c) == CP_OK && c.count == 1 && c.rows[0].reason == CP_REASON_VERSION); }
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "0", "17", "1", "42"), 1) == CP_REASON_CAPACITY);
    CHECK(one(OLD8(INV_A, "bloodgulch", "6", "0", "2", "1", "42"), 1) == CP_REASON_MODE);   /* no such mode */
    CHECK(one(OLD8(INV_A, "prisoner", "2", "0", "2", "1", "42"), 1) == CP_REASON_CANDIDATE && one(OLD8(INV_A, "dangercanyon", "2", "0", "2", "1", "42"), 1) == CP_REASON_MAP);   /* every stock map we ship (#538); a PC-only map is not */
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "2", "2", "1", "42"), 1) == CP_REASON_FULL);
    /* Age, hosting and label fields. */
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t9999\n", 1) == CP_REASON_STALE);
    /* Dedicated servers are joinable in the table in force (a v42 dedicated server admits broadband consoles);
     * a table that refuses them still sees the hosting field, both label forms. */
    CHECK(crossplay_limits()->allow_dedicated);
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t3\t0\t0\t\tNA\tpc_linux\tdedicated\tdelta\tx\n", 1) == CP_REASON_CANDIDATE);
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t2\t0\t0\t\t\t\t\topence\t\tSlayer\t\t\t\t\t\topence_server\n", 1) == CP_REASON_CANDIDATE);
    no_dedicated = *crossplay_limits(); no_dedicated.allow_dedicated = 0; limits = &no_dedicated;
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t3\t0\t0\t\tNA\tpc_linux\tdedicated\tdelta\tx\n", 1) == CP_REASON_DEDICATED);
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t3\t0\t0\t\tNA\tpc_linux\tplayer\tdelta\tpc_linux:2\n", 1) == CP_REASON_CANDIDATE);
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t2\t0\t0\t\t\t\t\topence\t\tSlayer\t\t\t\t\t\topence_server\n", 1) == CP_REASON_DEDICATED);
    CHECK(!strcmp(c.rows[0].gametype, "Slayer"));
    /* A label that only starts like the word is not one; extra fields ignored. */
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t2\t0\t0\t\t\t\t\t\t\t\t\t\t\t\t\topence_serverX\textra\tmore\n", 1) == CP_REASON_CANDIDATE);
    CHECK(one(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42\t3\t0\t0\t\tNA\tpc\tdedicatedly\n", 1) == CP_REASON_CANDIDATE);
    limits = NULL;
    /* Malformed rows drop and count. */
    CHECK(parse("short\tH\tm\t2\t0\t2\t1\t42\n", 1) == CP_ERR_NO_VALID_ROWS && c.malformed == 1);
    CHECK(parse("gggggggggggggggggggggggggggggggggggggggggggggggggggggggggggggggg\tH\tm\t2\t0\t2\t1\t42\n", 1) == CP_ERR_NO_VALID_ROWS);
    CHECK(parse(INV_A "a\tH\tm\t2\t0\t2\t1\t42\n", 1) == CP_ERR_NO_VALID_ROWS);
    CHECK(parse(INV_A "\tH\tm\t2\t0\t2\t1\n", 1) == CP_ERR_NO_VALID_ROWS); /* missing version */
    CHECK(parse(OLD8(INV_A, "m", "2x", "0", "2", "1", "42"), 1) == CP_ERR_NO_VALID_ROWS);
    CHECK(parse(OLD8(INV_A, "m", "2", "-1", "2", "1", "42"), 1) == CP_ERR_NO_VALID_ROWS);
    CHECK(parse(OLD8(INV_A, "m", "2", "0", "0", "1", "42"), 1) == CP_ERR_NO_VALID_ROWS);
    CHECK(parse(OLD8(INV_A, "m", "2", "0", "2", "1", "99999999999"), 1) == CP_ERR_NO_VALID_ROWS);
    CHECK(parse(OLD8(INV_A, "m", "2", "0", "2", "", "42"), 1) == CP_ERR_NO_VALID_ROWS);
    /* Unknown version is refused, not relabelled. */
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "0", "2", "1", "17960"), 1) == CP_REASON_VERSION);
    CHECK(c.rows[0].version == 17960);
    /* Name sanitising: UTF-8, bad UTF-8, controls, length. */
    CHECK(one(INV_A "\t\xC3\xA9x\xF0\x9F\x98\x80y\xFFz\x01\tm\t2\t0\t2\t1\t42\n", 1) == CP_REASON_MAP);
    CHECK(!strcmp(c.rows[0].name, "?x?y?z?"));
    CHECK(one(INV_A "\t\xE2\x82z\tm\t2\t0\t2\t1\t42\n", 1) == CP_REASON_MAP);
    CHECK(!strcmp(c.rows[0].name, "?z"));
    {
        static char big[6000];
        strcpy(big, INV_A "\t");
        memset(big + strlen(big), 'n', 100);
        strcat(big, "\tbloodgulch\t2\t0\t2\t1\t42\n");
        CHECK(one(big, 1) == CP_REASON_CANDIDATE);
        CHECK(strlen(c.rows[0].name) == 32);
        /* Over-long map cannot match. */
        strcpy(big, INV_A "\tH\tbloodgulch");
        { size_t e = strlen(big); memset(big + e, 'm', 60); big[e + 60] = 0; }
        strcat(big, "\t2\t0\t2\t1\t42\n");
        CHECK(one(big, 1) == CP_REASON_MAP);
        CHECK(!c.rows[0].map[0]);
        /* Oversized row is skipped, the next one survives. */
        size_t n = strlen(strcpy(big, INV_A "\tH\tm\t2\t0\t2\t1\t42\t1\t0\t0\t"));
        memset(big + n, 'r', 4200); big[n + 4200] = 0;
        strcat(big, "\n" OLD8(INV_B, "bloodgulch", "2", "0", "2", "1", "42"));
        CHECK(parse(big, 1) == CP_OK && c.oversized == 1 && c.count == 1 && !strcmp(c.rows[0].invite, INV_B));
    }
    /* Duplicates by whole invite; same name and map stay separate games. */
    CHECK(parse(OLD8(INV_A, "m", "2", "0", "2", "1", "42") OLD8(INV_A, "m", "2", "0", "2", "1", "42")
                OLD8(INV_B, "m", "2", "0", "2", "1", "42"), 1) == CP_OK);
    CHECK(c.count == 2 && c.duplicates == 1);
    CHECK(crossplay_catalog_find(&c, INV_B) != NULL && crossplay_catalog_find(&c, INV_C) == NULL);
    /* Uppercase hex is the same identity. CRLF and blank lines are harmless. */
    CHECK(parse("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\tH\tbloodgulch\t2\t0\t2\t1\t42\r\n\n", 1) == CP_OK);
    CHECK(c.count == 1 && !strcmp(c.rows[0].invite, INV_A) && c.rows[0].reason == CP_REASON_CANDIDATE && c.lines == 1);
    /* Empty, truncated, oversized bodies are distinct failures. */
    CHECK(parse("", 1) == CP_ERR_EMPTY_BODY);
    CHECK(parse(INV_A "\tH\tbloodgulch\t2\t0\t2\t1\t42", 1) == CP_ERR_TRUNCATED);
    {
        static char body[CROSSPLAY_BODY_MAX + 2];
        memset(body, '\n', sizeof body);
        crossplay_catalog_init(&c, store, CROSSPLAY_ROWS, 1, crossplay_limits());
        CHECK(crossplay_catalog_feed(&c, body, sizeof body) == CP_ERR_TOO_LARGE);
        CHECK(crossplay_catalog_finish(&c) == CP_ERR_TOO_LARGE);
    }
    /* Bounded view keeps the best rows and says it is partial; scan limit holds. */
    {
        static char body[CROSSPLAY_BODY_MAX];
        char *p = body;
        for (unsigned i = 0; i < 300; i++) {
            const int good = i == 250 || i == 299;
            p += sprintf(p, "%064x\tH\t%s\t2\t0\t%s\t1\t42\n", i + 1, good ? "bloodgulch" : "m", good ? "2" : "16");
            if ((size_t)(p - body) > sizeof body - 256) break;
        }
        CHECK(parse(body, 1) == CP_OK);
        CHECK(c.count == CROSSPLAY_ROWS && c.overflow);
        CHECK(c.unscanned == 44);
        CHECK(c.reasons[CP_REASON_CANDIDATE] == 1); /* row 299 is past the scan limit */
        char want[65]; sprintf(want, "%064x", 251);
        CHECK(crossplay_catalog_find(&c, want) && crossplay_catalog_find(&c, want)->reason == CP_REASON_CANDIDATE);
    }
    /* Chunking cannot change the answer. */
    {
        const char *s = OLD8(INV_A, "levels\\test\\bloodgulch\\bloodgulch", "2", "1", "2", "1", "42")
                        INV_B "\tH\tbloodgulch\t2\t0\t2\t1\t42\t3\t0\t0\tr\tNA\tpc\tdedicated\n";
        crossplay_catalog_init(&c, store, CROSSPLAY_ROWS, 1, crossplay_limits());
        for (size_t i = 0; s[i]; i++) crossplay_catalog_feed(&c, s + i, 1);
        CHECK(crossplay_catalog_finish(&c) == CP_OK && c.count == 2);
        CHECK(c.rows[0].reason == CP_REASON_CANDIDATE && c.rows[1].reason == CP_REASON_CANDIDATE);
        /* Hosting detection survives byte-at-a-time chunks: seen through a table that refuses dedicated. */
        crossplay_catalog_init(&c, store, CROSSPLAY_ROWS, 1, &no_dedicated);
        for (size_t i = 0; s[i]; i++) crossplay_catalog_feed(&c, s + i, 1);
        CHECK(crossplay_catalog_finish(&c) == CP_OK && c.count == 2);
        CHECK(c.rows[0].reason == CP_REASON_CANDIDATE && c.rows[1].reason == CP_REASON_DEDICATED);
    }
    /* route off: never a candidate. */
    CHECK(one(OLD8(INV_A, "bloodgulch", "2", "1", "2", "1", "42"), 0) != CP_REASON_CANDIDATE);
    printf("crossplay_catalog: %d failures sizeof=%u\n", failures, (unsigned)sizeof c);
    return failures != 0;
}
