/* The Dreamcast name ending on the crossplay path (src/xp_name.h): made, read and cut. Run by tests/test_xp_name.py. */
#include "xp_name.h"
#include <stdio.h>
static unsigned failures, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
int main(void) {
    char out[XP_NAME_MAX + 1u], n[16];
    xp_name_make(out, "VALKYRIE", 1); CHECK(!strcmp(out, "VALKYRIE(F)") && strlen(out) == XP_NAME_MAX);   /* an 8 character custom name + the ending = 11, OpenCE's limit */
    xp_name_make(out, "VALKYRIE", 0); CHECK(!strcmp(out, "VALKYRIE(M)"));
    xp_name_make(out, "JV-1", 1); CHECK(!strcmp(out, "JV-1(F)") && strlen(out) == 7);                     /* a 4 character callsign */
    xp_name_make(out, "SPARTAN", 0); CHECK(!strcmp(out, "SPARTAN(M)"));
    xp_name_make(out, "", 1); CHECK(!strcmp(out, "SPARTAN(F)"));                                          /* no name: the default, as the caller's */
    xp_name_make(out, "LONGERTHAN8", 0); CHECK(!strcmp(out, "LONGERTH(M)"));                              /* never past 11 */
    xp_name_make(out, "A|B:C(D)", 1); CHECK(!strcmp(out, "ABC(D)(F)"));                                   /* '|' and ':' left out, '(' ')' kept */
    /* reading: only the exact ending counts */
    CHECK(xp_name_tag("VALKYRIE(F)") == XP_NAME_FEMALE && xp_name_tag("JV-1(M)") == XP_NAME_MALE);
    CHECK(xp_name_tag("Bob") == XP_NAME_NONE && xp_name_tag("") == XP_NAME_NONE && xp_name_tag(NULL) == XP_NAME_NONE);
    CHECK(xp_name_tag("Bob(f)") == XP_NAME_NONE && xp_name_tag("Bob (F) ") == XP_NAME_NONE && xp_name_tag("Bob(X)") == XP_NAME_NONE && xp_name_tag("Bob[F]") == XP_NAME_NONE);
    CHECK(xp_name_tag("(F)") == XP_NAME_NONE);                                                            /* nothing but the ending: a name, not a mark */
    CHECK(xp_name_tag("PCGuy(F)") == XP_NAME_FEMALE);                                                     /* a PC player whose own name ends so reads as a Dreamcast: accepted */
    /* cutting: the ending off, anything else untouched */
    strcpy(n, "VALKYRIE(F)"); CHECK(xp_name_strip(n) == XP_NAME_FEMALE && !strcmp(n, "VALKYRIE"));
    strcpy(n, "JV-1(M)"); CHECK(xp_name_strip(n) == XP_NAME_MALE && !strcmp(n, "JV-1"));
    strcpy(n, "Bob (F)"); CHECK(xp_name_strip(n) == XP_NAME_FEMALE && !strcmp(n, "Bob "));               /* the ending only: the space stays the name's */
    strcpy(n, "Plain"); CHECK(xp_name_strip(n) == XP_NAME_NONE && !strcmp(n, "Plain"));
    strcpy(n, "A(F)(M)"); CHECK(xp_name_strip(n) == XP_NAME_MALE && !strcmp(n, "A(F)"));                  /* one ending, once */
    /* made, then read back */
    xp_name_make(out, "KILO", 1); strcpy(n, out); CHECK(xp_name_strip(n) == XP_NAME_FEMALE && !strcmp(n, "KILO"));
    printf("xp_name: %u failures, %u checks\n", failures, checks);
    return failures != 0;
}
