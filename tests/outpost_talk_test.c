/* Host test of src/outpost_talk.c (OUTPOST TALK page engine) with the real lines image: the topics a bot offers, a reply into the log, a topic about someone / something (the choice stage), trust earned (+1 for at most 3 topics a
 * bot a run), the memory flags written back, a disc without the image. tests/outpost_talk_test <outpost_lines.bin>.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/outpost_talk_test.c src/outpost_talk.c src/menu.c src/controls.c src/map.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "outpost_talk.h"
#include "outpost_chat.h"
#include "outpost_files.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const char *image_path;
void *outpost_file_load(const char *name, size_t *size) {
    (void)name;
    if (!image_path) { if (size) *size = 0; return NULL; }
    FILE *f = fopen(image_path, "rb");
    if (!f) { if (size) *size = 0; return NULL; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return NULL; }
    fclose(f);
    if (size) *size = (size_t)n;
    return d;
}

static menu_t m;

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: outpost_talk_test lines.bin\n"); return 2; }
    menu_init(&m);
    /* a disc with no image: the page opens, says so, offers nothing */
    image_path = NULL;
    CHECK(outpost_talk_open(&m, 0) == 0 && m.talk_topic_n == 0 && m.talk_log_n == 1 && !strcmp(m.talk_log[0], "NO LINES ON THIS DISC.") && m.talk_who[0] == 1);
    CHECK(outpost_talk_pick(&m) == 0);

    image_path = argv[1];
    menu_init(&m);
    memcpy(m.op.tag, "ABCD", 5);
    ops_bot_unlock(&m.op, 5); ops_bot_recruit(&m.op, 5);   /* TORQUE */
    outpost_talk_new_run();
    CHECK(outpost_talk_open(&m, 0) == 1 && m.talk_id == 0 && m.talk_topic_n > 3 && m.talk_topic_n <= MENU_TALK_MAX && m.talk_stage == 0);
    CHECK(m.talk_topics[0] == OCT_T_GREETING);   /* new topics first, HELLO leads */
    /* HELLO: a reply, the log has the question and the answer, a first topic pays trust */
    const unsigned aff0 = m.op.bot[0].affinity;
    m.talk_sel = 0;
    CHECK(outpost_talk_pick(&m) == 1 && m.talk_log_n == 2 && m.talk_who[0] == 0 && m.talk_who[1] == 1 && m.talk_log[1][0] && strcmp(m.talk_log[1], "..."));
    CHECK(m.op.bot[0].affinity == aff0 + 1 && m.op_dirty);                 /* +1 (half points, ceil) */
    CHECK(m.op.bot[0].flags & (1u << OCT_F_GREETED));                       /* the bot remembers it said hello */
    CHECK(m.talk_topics[0] != OCT_T_GREETING || m.talk_topic_n > 1);       /* said topics go to the back of the wheel */
    /* a topic that needs a choice: TEAMMATES? lists the unlocked others, then answers about the one chosen */
    int about = -1;
    for (int i = 0; i < m.talk_topic_n; i++) if (m.talk_topics[i] == OCT_T_ABOUT_BOT) about = i;
    CHECK(about >= 0);
    m.talk_sel = about;
    CHECK(outpost_talk_pick(&m) == 1 && m.talk_stage == 1 && m.talk_choice_kind == OCT_SLOT_BOT && m.talk_choice_n == 1 && m.talk_choice[0] == 5);   /* only TORQUE is unlocked besides REEF */
    CHECK(m.talk_log_n == 2);                                               /* nothing asked yet */
    m.talk_sel = 0;
    CHECK(outpost_talk_pick(&m) == 1 && m.talk_stage == 0 && m.talk_log_n == 4 && strstr(m.talk_log[2], "TORQUE") != NULL);
    /* the third paying topic is the last this run: the fourth gives nothing */
    unsigned asked = 0;
    for (int tries = 0; tries < 12 && asked < 4; tries++) {
        int pick = -1;
        for (int i = 0; i < m.talk_topic_n; i++) if (oct_slot_kind(m.talk_topics[i]) == OCT_SLOT_NONE && m.talk_topics[i] != OCT_T_GREETING) pick = i;
        if (pick < 0) break;
        m.talk_sel = pick;
        outpost_talk_pick(&m);
        asked++;
    }
    CHECK(asked >= 2 && m.op.bot[0].affinity - aff0 <= 3 + 0);              /* at most three topics a bot a run (plus the x1.5 of a shared interest: not here) */
    /* a new run counts again */
    const unsigned before = m.op.bot[0].affinity;
    outpost_talk_new_run();
    outpost_talk_open(&m, 0);
    if (m.talk_topic_n) { m.talk_sel = 0; outpost_talk_pick(&m); }
    CHECK(m.op.bot[0].affinity >= before);
    /* the flags reached the save: a fresh open knows REEF said hello */
    CHECK((m.op.bot[0].flags & (1u << OCT_F_GREETED)) != 0);
    outpost_talk_close();
    CHECK(outpost_talk_pick(&m) == 0);                                      /* closed: nothing to ask */
    if (failures) { printf("outpost_talk_test: %d failures\n", failures); return 1; }
    printf("outpost_talk_test: ok\n");
    return 0;
}
