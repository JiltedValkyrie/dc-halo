/* Host test of src/firefight_bots.h (the bot characters and their lines): prints one "bot|name|full|age|colour" row per bot for
 * tests/test_firefight_bots.py to compare with docs/archive/firefight/FIREFIGHT_BOTS.md. gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_bots_test.c -o t && ./t */
#include <stdio.h>
#include <string.h>
#include "firefight_bots.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    int total = 0;
    for (int b = 0; b < FFB_BOTS; b++) {
        const ffb_person_t *p = &ffb_people[b];
        CHECK(p->name[0] && p->full[0] && p->colour[0] && p->backstory[0] && p->namesake[0] && p->saying[0] && p->fight_tell[0]);
        CHECK(p->age >= 18 && p->age < 60 && p->talk >= 1 && p->talk <= 4 && (p->argb >> 24) == 0xff);
        for (int c = b + 1; c < FFB_BOTS; c++) CHECK(strcmp(p->name, ffb_people[c].name) && strcmp(p->full, ffb_people[c].full) && p->argb != ffb_people[c].argb);
        for (int s = 0; s < FFC_S_COUNT; s++) {
            int n = 0;
            const int want = s < FFC_S_EVENTS ? 6 : 4;   /* the vehicle events and the vehicle answers have 6, the others 8 / 6: every situation has at least this many */
            for (int v = 0; v < FFB_VARIANTS; v++) {
                const char *line = ffb_say[b][s][v];
                if (!line) { for (int w = v; w < FFB_VARIANTS; w++) CHECK(!ffb_say[b][s][w]); break; }   /* NULL padding only at the end */
                n++;
                total++;
                const int len = (int)strlen(line);
                CHECK(len >= 2 && len <= FFB_LINE_MAX);
                for (int k = 0; k < len; k++) CHECK((unsigned char)line[k] >= 0x20 && (unsigned char)line[k] < 0x7f);
                for (int w = 0; w < v; w++) CHECK(strcmp(ffb_say[b][s][w], line) != 0);   /* no repeats inside a situation */
            }
            CHECK(n >= want);
        }
    }
    CHECK(total == 1002);
    /* distinct voices: no line is shared by two bots inside a situation */
    for (int s = 0; s < FFC_S_COUNT; s++)
        for (int a = 0; a < FFB_BOTS; a++) for (int c = a + 1; c < FFB_BOTS; c++)
            for (int v = 0; v < FFB_VARIANTS && ffb_say[a][s][v]; v++)
                for (int w = 0; w < FFB_VARIANTS && ffb_say[c][s][w]; w++)
                    if (!strcmp(ffb_say[a][s][v], ffb_say[c][s][w])) { printf("shared line, situation %d, bots %d and %d: %s\n", s, a, c, ffb_say[a][s][v]); failures++; }
    /* no pronouns field (her ruling 2026-10-24): the genders show in the backstory text: REEF and QUILL are women, KILN is a man; the driving traits */
    CHECK(!strcmp(ffb_people[2].name, "QUILL") && strstr(ffb_people[2].backstory, " her ") && strstr(ffb_people[2].backstory, " she "));
    CHECK(strstr(ffb_people[0].backstory, " she ") && !strstr(ffb_people[0].backstory, " he "));
    CHECK(strstr(ffb_people[1].backstory, "He ") && !strstr(ffb_people[1].backstory, " she "));
    CHECK(ffb_people[0].drive_pref == FFB_PREF_LOVES && ffb_people[1].drive_pref == FFB_PREF_IF_NOBODY && ffb_people[2].drive_pref == FFB_PREF_REFUSES);
    for (int b = 0; b < FFB_BOTS; b++)
        printf("%d|%s|%s|%d|%s\n", b, ffb_people[b].name, ffb_people[b].full, ffb_people[b].age, ffb_people[b].colour);
    if (failures) { printf("firefight_bots_test: %d failures\n", failures); return 1; }
    printf("firefight_bots_test: ok\n");
    return 0;
}
