/* The credits roll's timeline and table (src/credits.c, src/credits_text.c). Run by tests/test_credits.py. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "credits.h"
#include "menu_widgets.h"   /* MW_DOSSIER_SAIRA */

static int near(float a, float b, float e) { return a - b < e && b - a < e; }

int main(void) {
    /* the table: the port's credits first, the movie's after them, no line longer than the 64 columns credits_play.c draws, ASCII only */
    assert(credits_line_count > 200);
    assert(credits_lines[0].kind == CREDITS_HEADER && !strcmp(credits_lines[0].text, "Halo: Dreamcast Evolved") && credits_lines[1].kind == CREDITS_BLANK);   /* the top category */
    assert(credits_lines[2].kind == CREDITS_HEADER && !strcmp(credits_lines[2].text, "Dreamcast Port"));
    assert(credits_lines[3].kind == CREDITS_NAME && !strcmp(credits_lines[3].text, "Jilted Valkyrie"));
    {   /* the DCE section credits the music: Jilted Valkyrie and Grimfel (the DISCOGRAPHY songs), a heading, two names, a blank */
        unsigned music = 0;
        while (music < credits_line_count && strcmp(credits_lines[music].text, "Music")) music++;
        assert(music == 5 && credits_lines[music].kind == CREDITS_HEADER && credits_lines[music - 1].kind == CREDITS_BLANK);
        assert(!strcmp(credits_lines[music + 1].text, "Jilted Valkyrie") && !strcmp(credits_lines[music + 2].text, "Grimfel") && credits_lines[music + 3].kind == CREDITS_BLANK);
    }
    {   /* names only, no social handles; Networking after Music, before Testers (Lead 2026-11-03) */
        unsigned net = 0;
        while (net < credits_line_count && strcmp(credits_lines[net].text, "Networking")) net++;
        assert(net == 9 && credits_lines[net].kind == CREDITS_HEADER && credits_lines[net - 1].kind == CREDITS_BLANK);
        assert(!strcmp(credits_lines[net + 1].text, "Steven Lamb") && !strcmp(credits_lines[net + 2].text, "CYPRESS") && credits_lines[net + 3].kind == CREDITS_BLANK);
        assert(!strcmp(credits_lines[net + 4].text, "Testers") && !strcmp(credits_lines[net + 5].text, "Falco Girgis") && !strcmp(credits_lines[net + 6].text, "Sega Guru") && !strcmp(credits_lines[net + 7].text, "Esppiral"));
        for (unsigned i = 0; i < credits_line_count; i++) assert(!strchr(credits_lines[i].text, '@'));
    }
    {   /* F-DOSSIER-SAIRA-DISC: the Saira credit rolls only when its pak ships (MW_DOSSIER_SAIRA 1) */
        int saira = 0;
        for (unsigned i = 0; i < credits_line_count; i++) saira += !strcmp(credits_lines[i].text, "Saira Semi Condensed");
        assert(saira == (MW_DOSSIER_SAIRA ? 1 : 0));
    }
    int port_end = -1, project_lead = -1, coffee = -1;
    for (unsigned i = 0; i < credits_line_count; i++) {
        const credits_line_t *l = &credits_lines[i];
        assert(l->text && strlen(l->text) <= 64);
        for (const char *c = l->text; *c; c++) assert(*c >= 32 && *c < 127);
        assert((l->kind == CREDITS_BLANK) == (l->text[0] == 0));
        if (!strcmp(l->text, "Coffee")) coffee = (int)i;
        if (!strcmp(l->text, "Project Lead") && project_lead < 0) project_lead = (int)i;
        if (i && l->kind == CREDITS_HEADER) assert(credits_lines[i - 1].kind == CREDITS_BLANK);   /* a gap before every heading */
    }
    port_end = coffee;
    assert(coffee > 0 && project_lead > coffee && project_lead - port_end == 7);   /* three blank lines between the port and the movie, then the movie's category line and its blank */
    assert(!strcmp(credits_lines[project_lead - 3].text, "Halo: Combat Evolved") && credits_lines[project_lead - 3].kind == CREDITS_HEADER && !strcmp(credits_lines[project_lead - 2].text, "The Original Halo Team"));
    /* the movie's own roll ends on its last name, then two blank lines and the port's closing notices (where the movie put its middleware line: the SH4ZAM and World Series copyright notices) */
    const unsigned last = credits_line_count - 1, wallace = last - 18;
    assert(!strcmp(credits_lines[wallace].text, "B. Wallace - Milo, Castle Argh"));
    assert(credits_lines[wallace + 1].kind == CREDITS_BLANK && credits_lines[wallace + 2].kind == CREDITS_BLANK);
    assert(!strcmp(credits_lines[wallace + 3].text, "SH4ZAM (c) 2025, 2026") && !strcmp(credits_lines[wallace + 6].text, "SH4DOW-DC") && !strcmp(credits_lines[wallace + 7].text, "(Rockfort/Fairy Shadows)") && !strcmp(credits_lines[wallace + 8].text, "Implementation: Jilted Valkyrie") && !strcmp(credits_lines[wallace + 9].text, "Copyright (c) 2026 Jilted Valkyrie") && !strcmp(credits_lines[wallace + 10].text, "Collaborator: cypressru") && !strcmp(credits_lines[wallace + 12].text, "SH4DER-CORE") && !strcmp(credits_lines[wallace + 13].text, "(Energy Sword/Hologram Glow)") && !strcmp(credits_lines[wallace + 14].text, "Copyright (c) 2026 Jilted Valkyrie") && credits_lines[wallace + 15].kind == CREDITS_BLANK && !strcmp(credits_lines[last].text, "Used with permission by John Brooks"));

    /* the scroll: the movie's 37.5 px a second, a little faster for the port's lines */
    float v = credits_speed();
    assert(v > 37.5f && v < 53.0f);   /* the port's credits and closing notices are about 50 px/s (the music timeline is fixed, so more lines mean faster; 50.4 with the two category lines, 2026-11-02) */
    assert(near(credits_line_y(0, CREDITS_TEXT_IN), CREDITS_BOTTOM, 0.01f));            /* the first line enters at the bottom at 2.55 s */
    assert(near(credits_line_y(credits_line_count - 1, CREDITS_TEXT_OUT), CREDITS_TOP - CREDITS_PITCH, 0.05f));   /* the last leaves the top at 151 s */
    assert(credits_line_y(5, 50.0f) < credits_line_y(5, 49.0f));

    /* the layers */
    credits_frame_t f;
    credits_frame(0.0f, &f);   assert(f.background == 0.0f && !f.done);
    credits_frame(60.0f, &f);  assert(f.background == 1.0f && f.stars == 0.0f && f.logo == 0.0f);
    credits_frame(155.0f, &f); assert(f.background == 0.0f && f.stars == 0.0f);   /* the gap of black between the text and the stars */
    credits_frame(160.0f, &f); assert(f.stars == 1.0f && f.flash == 0.0f);
    credits_frame(166.0f, &f); assert(f.flash == 1.0f && f.stars == 0.0f);
    credits_frame(170.0f, &f); assert(f.logo == 1.0f && f.flash == 0.0f);
    credits_frame(174.0f, &f); assert(f.logo > 0.0f && f.logo < 1.0f && !f.done);
    credits_frame(175.0f, &f); assert(f.logo == 0.0f && f.done);
    printf("credits: %u lines, %.2f px/s\n", credits_line_count, (double)v);
    return 0;
}
