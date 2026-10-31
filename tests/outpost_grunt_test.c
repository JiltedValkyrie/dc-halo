/* Host test: a byte edited HALOPOST save that carries a banned or reserved callsign (Halo: DCE DEPARTURE, not OpenCE; docs/archive/outpost/OUTPOST.md "GRUNT").
 * ops_sanitize keeps such a tag as it is (it never asks the callsign rules), main.c hands it to level_set_outpost_player unchanged, and oa_body then
 * gives the Covenant grunt while oc_label gives the others LOSR: the saved callsign is never rewritten.
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/outpost_grunt_test.c src/outpost_vmu.c */
#include <stdio.h>
#include <string.h>
#include "outpost_save.h"
#include "outpost_armour.h"
#include "outpost_callsigns.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

/* a good file for tag "MAYA", then its tag bytes edited (body bytes 0..2 and 15) and the CRC fixed: what a save editor does */
static void edited_file(uint8_t *file, const char *tag4) {
    ops_t o;
    ops_default(&o);
    memcpy(o.tag, "MAYA", 5);
    ops_pack(&o, file);
    uint8_t *b = file + OPS_HEADER_BYTES;
    memcpy(b, tag4, 3);
    b[15] = (uint8_t)tag4[3];
    ops_put32(file + 8, ops_crc(b, ops_get16(file + 6)));
}

int main(void) {
    static const char *const refused[] = { "LOSR", "ANAL", "NCST", "FAGG", "NIGR", "RAPE", "PEDO", "SPIC", "REEF", "KILN", "HASP", "FA-G", "QUIL" };
    static const char *const clean[] = { "MAYA", "COOL", "CUM1", "SG-1", "A1B2", "WXYZ" };
    for (unsigned i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
        uint8_t file[OPS_FILE_BYTES];
        edited_file(file, refused[i]);
        ops_t r;
        const int rc = ops_unpack(&r, file, OPS_FILE_BYTES);
        CHECK(rc == 0, "%s: the edited file reads", refused[i]);
        const int want = oc_class(refused[i]) >= OC_BANNED;   /* QUIL is a prefix of the reserved QUILL: not refused */
        CHECK(!strcmp(r.tag, refused[i]), "%s: the loaded tag is %s", refused[i], r.tag);   /* sanitise keeps it: the file's tag is never rewritten on load */
        for (unsigned tier = 0; tier < 3; tier++) for (int female = 0; female < 2; female++) {
            const oa_body_t b = oa_body(tier, female, r.tag);   /* main.c outpost_run_setup passes the loaded tag as it is */
            CHECK((b.body == OB_GRUNT) == (want != 0) && b.grunt == (uint8_t)want, "%s tier %u female %d: body %u", refused[i], tier, female, b.body);
        }
        CHECK(!strcmp(oc_label(r.tag), want ? "LOSR" : r.tag), "%s: label", refused[i]);
        /* saving the profile again keeps the tag bytes: ops_pack never asks the callsign rules */
        uint8_t again[OPS_FILE_BYTES];
        ops_pack(&r, again);
        CHECK(!memcmp(again + OPS_HEADER_BYTES, file + OPS_HEADER_BYTES, 3) && again[OPS_HEADER_BYTES + 15] == file[OPS_HEADER_BYTES + 15], "%s: saved tag bytes changed", refused[i]);
        ops_t r2;
        CHECK(ops_unpack(&r2, again, OPS_FILE_BYTES) == 0 && !strcmp(r2.tag, refused[i]), "%s: second round trip", refused[i]);
    }
    for (unsigned i = 0; i < sizeof(clean) / sizeof(clean[0]); i++) {
        uint8_t file[OPS_FILE_BYTES];
        edited_file(file, clean[i]);
        ops_t r;
        CHECK(ops_unpack(&r, file, OPS_FILE_BYTES) == 0 && !strcmp(r.tag, clean[i]), "%s: clean tag loads", clean[i]);
        for (unsigned tier = 0; tier < 3; tier++) for (int female = 0; female < 2; female++) CHECK(oa_body(tier, female, r.tag).body != OB_GRUNT, "%s must not be the grunt", clean[i]);
        CHECK(!strcmp(oc_label(r.tag), clean[i]), "%s: label is the callsign", clean[i]);
    }
    {   /* a lower case edit does not survive ops_sanitize (the first character must be A-Z or 0-9: it becomes S): the rule is on the oa_body side for it, tests/outpost_armour_test.c */
        uint8_t file[OPS_FILE_BYTES];
        edited_file(file, "anal");
        ops_t r;
        CHECK(ops_unpack(&r, file, OPS_FILE_BYTES) == 0 && !strcmp(r.tag, "S") && oa_body(1, 0, r.tag).body != OB_GRUNT, "lower case edit reads as S: %s", r.tag);
    }
    if (failures) { printf("outpost_grunt_test: %d FAILED\n", failures); return 1; }
    printf("outpost_grunt_test: ok\n");
    return 0;
}
