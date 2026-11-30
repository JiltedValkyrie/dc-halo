/* The credits roll's timeline and table (src/credits.c, src/credits_text.c). Run by tests/test_credits.py. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "credits.h"
#include "menu_widgets.h"   /* MW_DOSSIER_SAIRA */
#ifndef MP_CHUPATHINGY
#define MP_CHUPATHINGY 0
#endif
#ifndef DCE_LICENSES_TXT
#define DCE_LICENSES_TXT 0
#endif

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
    {   /* names only, no social handles; Server Hosting (Steven Lamb) after Music, then Testers, then Contributors (Steven Lamb, CYPRESS; CYPRESS wrote no networking code, her order 2026-11-30) */
        unsigned net = 0;
        while (net < credits_line_count && strcmp(credits_lines[net].text, "Dreamcast Server Hosting by")) net++;
        assert(net == 9 && credits_lines[net].kind == CREDITS_HEADER && credits_lines[net - 1].kind == CREDITS_BLANK);
        assert(!strcmp(credits_lines[net + 1].text, "Steven Lamb") && credits_lines[net + 2].kind == CREDITS_BLANK);
        assert(!strcmp(credits_lines[net + 3].text, "Testers") && !strcmp(credits_lines[net + 4].text, "Falco Girgis") && !strcmp(credits_lines[net + 5].text, "Sega Guru") && !strcmp(credits_lines[net + 6].text, "Esppiral") && credits_lines[net + 7].kind == CREDITS_BLANK);
        assert(credits_lines[net + 8].kind == CREDITS_HEADER && !strcmp(credits_lines[net + 8].text, "Contributors"));
        assert(!strcmp(credits_lines[net + 9].text, "Steven Lamb") && !strcmp(credits_lines[net + 10].text, "CYPRESS") && credits_lines[net + 11].kind == CREDITS_BLANK);
        for (unsigned i = 0; i < credits_line_count; i++) assert(strcmp(credits_lines[i].text, "Networking"));
        for (unsigned i = 0; i < credits_line_count; i++) assert(!strchr(credits_lines[i].text, '@'));
    }
    {   /* F-DOSSIER-SAIRA-DISC: the Saira credit rolls only when its pak ships (MW_DOSSIER_SAIRA 1) */
        int saira = 0;
        for (unsigned i = 0; i < credits_line_count; i++) saira += !strcmp(credits_lines[i].text, "Saira Semi Condensed");
        assert(saira == (MW_DOSSIER_SAIRA ? 2 : 0));   /* the Typeface block and the Licences block, one each */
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
    const unsigned last = credits_line_count - 1;
    unsigned wallace = 0, lic = 0, n_mbed = 0, n_kcp = 0, n_chupa = 0, n_disc = 0, n_texts = 0;
    for (unsigned i = 0; i < credits_line_count; i++) {
        if (!strcmp(credits_lines[i].text, "B. Wallace - Milo, Castle Argh")) wallace = i;
        if (!strcmp(credits_lines[i].text, "Licences")) lic = i;
        n_mbed += !strcmp(credits_lines[i].text, "Mbed TLS");
        n_kcp += !strcmp(credits_lines[i].text, "KCP");
        n_chupa += !strcmp(credits_lines[i].text, "OpenCE, ChupathingyCE");
        n_disc += strstr(credits_lines[i].text, "text on the disc") != NULL;
        n_texts += strstr(credits_lines[i].text, "LICENSES.TXT") != NULL;
        assert(!strstr(credits_lines[i].text, "HOLDER") && !strstr(credits_lines[i].text, "TODO") && !strstr(credits_lines[i].text, "XXX"));   /* no placeholder text ever on screen */
        assert(!strstr(credits_lines[i].text, "Blue Shift") || !strcmp(credits_lines[i].text, "Copyright 2000 Blue Shift, Inc."));   /* the year the code says */
    }
    assert(wallace && lic == wallace + 3 && credits_lines[lic].kind == CREDITS_HEADER);   /* the movie's last name, two blanks, the Licences block */
    assert(credits_lines[wallace + 1].kind == CREDITS_BLANK && credits_lines[wallace + 2].kind == CREDITS_BLANK && credits_lines[lic + 1].kind == CREDITS_BLANK);
    {   /* every component, in order: name, holder, licence (#74); the Brooks shadows are permission, not a licence; SH4DER-PVR (SH4DOW-DC is part of it, no line of its own) names its holder */
        static const char *const want[] = { "KallistiOS", "(c) 1997-2024 KallistiOS Contributors", "KOS License (BSD)", "", "SH4ZAM", "(c) 2025, 2026 Falco Girgis", "and SH4ZAM Contributors, MIT License", "",
                                            "mkdcdisc", "(c) 2022-2026 Simulant", "and contributors, MIT License", "", "newlib", "BSD-style notices", "",
                                            "SH4DER-PVR", "(Energy Sword/Hologram Glow)", "Copyright (c) 2026 Jilted Valkyrie", "Collaborator: cypressru" };
        for (unsigned k = 0; k < sizeof want / sizeof want[0]; k++) assert(!strcmp(credits_lines[lic + 2 + k].text, want[k]));
        const unsigned dow = lic + 2 + sizeof want / sizeof want[0];
        assert(strstr(credits_lines[dow - 2].text, "Jilted Valkyrie"));   /* the holder line sits on the SH4DER-PVR credit */
        for (unsigned k = 0; k < credits_line_count; k++) assert(!strstr(credits_lines[k].text, "SH4DOW"));   /* no SH4DOW-DC line (her order 2026-11-27: it is part of SH4DER-PVR) */
    }
    {   /* the Brooks entry, whole, and the port's own entry */
        unsigned w = 0;
        while (w < credits_line_count && strcmp(credits_lines[w].text, "World Series shadows")) w++;
        assert(w < credits_line_count - 4 && !strcmp(credits_lines[w + 1].text, "Written by John Brooks") && !strcmp(credits_lines[w + 2].text, "Copyright 2000 Blue Shift, Inc.") &&
               !strcmp(credits_lines[w + 3].text, "Used with permission") && credits_lines[w + 4].kind == CREDITS_BLANK && !strcmp(credits_lines[w + 5].text, "Dreamcast port code"));
#if MP_CHUPATHINGY
        assert(!strcmp(credits_lines[w + 6].text, "This online disc as a whole:") && !strcmp(credits_lines[w + 7].text, "GNU AGPL 3.0, source on the disc"));
#else
        assert(!strcmp(credits_lines[w + 6].text, "(c) 2026 Jilted Valkyrie, MIT License"));
#endif
    }
    for (unsigned i = 0; i + 2 < credits_line_count; i++) {   /* the holders Parity confirmed (Monocypher: monocypher.c:14) */
        if (!strcmp(credits_lines[i].text, "Monocypher")) assert(!strcmp(credits_lines[i + 1].text, "(c) 2017-2020 Loup Vaillant") && !strcmp(credits_lines[i + 2].text, "BSD 2-Clause License"));
        if (!strcmp(credits_lines[i].text, "KCP")) assert(!strcmp(credits_lines[i + 1].text, "(c) 2017 Lin Wei") && !strcmp(credits_lines[i + 2].text, "MIT License"));
    }
    /* ONE roll on every disc (her order 2026-11-27): the networking libraries are named in every build, campaign too; only the statements about the disc itself differ (the AGPL line, the source pointer) */
    assert(n_mbed == 1u && n_kcp == 1u && n_chupa == 1u);
    {
        unsigned n_source = 0;
        for (unsigned i = 0; i < credits_line_count; i++) n_source += strstr(credits_lines[i].text, "SOURCE.TXT") != NULL;
        assert(n_source == ((MP_CHUPATHINGY && DCE_LICENSES_TXT) ? 1u : 0u));
    }
    assert(n_disc == (DCE_LICENSES_TXT ? 1u : 0u)   /* the SH4DER-PVR credit alone since 2026-11-27 (SH4DOW-DC had its own) */ && n_texts == (DCE_LICENSES_TXT ? 1u : 0u));
    assert(!strcmp(credits_lines[last].text, DCE_LICENSES_TXT ? "LICENSES.TXT on the disc" : MP_CHUPATHINGY ? "GNU AGPL 3.0, source on the disc" : "(c) 2026 Jilted Valkyrie, MIT License"));

    /* the scroll: the movie's 37.5 px a second, a little faster for the port's lines */
    float v = credits_speed();
    assert(v > 37.5f && v < 58.0f);   /* the port's credits and closing notices are about 50 px/s (the music timeline is fixed, so more lines mean faster; 50.4 with the two category lines, 2026-11-02; the Licences block, #74: 54.6 campaign, 57.3 the crossplay image with every pointer line on, 342 -> 360 / 379 lines) */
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
