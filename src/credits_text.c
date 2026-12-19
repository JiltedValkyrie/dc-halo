/* The lines of the credits roll (src/credits.h): ONE roll on every disc (2026-11-27); only the two statements about the disc itself (the online disc's AGPL line and its source
 * pointer) depend on MP_CHUPATHINGY. First the Dreamcast port's own credits (the names listed, 2026-10-22), then Halo's credits as the
 * original credits movie shows them (bink/credits.bik on the Xbox disc, attract_mode.c:222 game_end_credits_start), transcribed from its frames in order and
 * spelling, its one typo ("Addtional Voices:") included. Left out: the movie's closing "Bink Video (c)1997-2001 by RAD Game Tools, Inc." line (no Bink
 * video plays here). ASCII only (the HUD font). */
#include "credits.h"
#include "menu_widgets.h"   /* MW_DOSSIER_SAIRA */
#include "dce_mem.h"

#ifndef MP_CHUPATHINGY
#define MP_CHUPATHINGY 0        /* the crossplay image (the networking build sets it) */
#endif
#ifndef DCE_LICENSES_TXT
#define DCE_LICENSES_TXT 0      /* 1 once LICENSES.TXT (and SOURCE.TXT) are on the disc: the roll never names a file that is not there */
#endif

#define H(s) { CREDITS_HEADER, s }
#define N(s) { CREDITS_NAME, s }
#define B { CREDITS_BLANK, "" }

const credits_line_t credits_lines[] = {
    /* the top category: the game itself (2026-11-02), then the port's own credits */
    H("Halo: Dreamcast Evolved"), B,
    /* the Dreamcast port */
    H("Dreamcast Port"), N("Jilted Valkyrie"), B,
    H("Music"), N("Jilted Valkyrie"), N("Grimfel"), B,
    H("Dreamcast Server Hosting by"), N("Steven Lamb"), B,
    H("Testers"), N("Falco Girgis"), N("Sega Guru"), N("Esppiral"), B,
    H("Contributors"), N("Steven Lamb"), N("CYPRESS"), B,   /* 2026-11-30: CYPRESS wrote no networking code (no "Networking" heading), Steven Lamb's code is still used (he keeps the hosting heading too) */
    H("Dreamcast Maths Library"), N("SH4ZAM by Falco Girgis"), B,
    H("Dreamcast SDK"), N("KallistiOS"), N("Megan Potter, Lawrence Sebald"), N("and the KallistiOS contributors"), B,
    H("Shadow Technique"), N("John Brooks"), N("World Series 2K2 renderer"), N("Used with permission"), B,
    H("Halo Reference"), N("OpenCE by the OpenCE team"), N("bnunu and punpckhdq (halo)"), N("Invader by SnowyMouse and Kavawuvi"), N("Halo 64 by Jack Tulli"), B,
#if MW_DOSSIER_SAIRA   /* F-DOSSIER-SAIRA-DISC: the typeface lines ship with dossier_fonts.pak only. At 0 Saira is on no theme (FEET FIRST loads nothing, DOSSIER v2 is the Halo fonts), the pak is not on the disc; the credit returns with the flag */
    H("Typeface"), N("Saira Semi Condensed"), N("The Saira Project Authors"), B,
#endif
    H("Tools"), N("Blender"), B,   /* the tools behind a shipped asset only (Scholar's list, 2026-11-13) */
    H("Additional Staff"), N("The Claude Squad"), N("Lead, Senior, Junior, Parity,"), N("Scholar, Gouache, Cortana"), B,   /* the names she knows, comma rows wrapped to the 266 px column (2026-11-13) */
    H("Special Thank You"), N("Coffee"), B, B, B,   /* the names above are credited once, where they worked (2026-11-13) */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* The multiplayer program's roll: the multiplayer of Halo 2 and of Halo: Combat Evolved, the
     * programming of both games, and the map designers. Each role is quoted from the games' own
     * credits or from a map's own description. */
    H("Halo 2 Multiplayer"),
    N("Halo 2 Multiplayer Map Pack:"), N("maps by Bungie, published by"),
    N("Microsoft Game Studios (2005)."), B,
    H("Multiplayer & User-Interface Lead"), N("Max Hoberman"), B,
    H("Lead Multiplayer Environment Artist"), N("Chris Carney"), B,
    H("Multiplayer Environment Artist"), N("Steve Cotton"), B,
    H("Halo: Combat Evolved Multiplayer"), B,
    H("Multiplayer Project Lead"), N("Michael Evans"), B,
    H("Multiplayer Programmers"), N("Adrian Perez"), N("Stefan Sinclair"), B,
    H("Multiplayer Lead Designer"), N("Hardy LeBel"), B,
    H("Multiplayer Artists"), N("Chris Carney"), N("Peter Marks"), N("Derrick Moore"),
    N("Stephen Okasaki"), B,
    H("Halo 2 Programming"), B,
    H("Project Lead"), N("Jason Jones"), B,
    H("Engineering Leads"), N("Charlie Gough"), N("Chris Butcher"), N("Michael Evans"),
    N("Ben Wallace"), B,
    H("Engineering"), N("Hao Chen"), N("Bernie Freidin"), N("Bart House"), N("Damian Isla"),
    N("Jason Major"), N("Eamon McKenzie"), N("Mat Noguchi"), N("Adrian Perez"),
    N("Stefan Sinclair"), N("Greg Snook"), N("Luke Timmins"), B,
    H("Additional Engineering"), N("Damien Neff"), N("Dan Weisman"), B,
    H("Test Tools Engineering"), N("Aaron Lieberman"), N("Luis Villegas"), N("Roger Wolfson"), B,
    H("Halo: Combat Evolved Programming"), B,
    H("Project Lead"), N("Jason Jones"), B,
    H("Programmers"), N("Chris Butcher"), N("Bernie Freidin"), N("Charlie Gough"),
    N("Mat Noguchi"), N("Matt Segur"), B,
    H("Additional Programming"), N("Eamon McKenzie"), N("Ben Wallace"), B,
    H("User Interface Programmer"), N("Stefan Sinclair"), B,
    H("Map Designers"), N("Tyson Green"), N("Rob Stokes"), N("Max Hoberman"), N("Steve Cotton"),
    N("Chris Carney"), N("Jaime Griesemer"), N("Hardy LeBel"), N("Stephen Okasaki"),
    N("Paul Bertone"), B, B,
#else
    /* Halo: Combat Evolved (credits.bik): the second category, the original team (2026-11-02) */
    H("Halo: Combat Evolved"), N("The Original Halo Team"), B,
    H("Project Lead"), N("Jason Jones"), B,
    H("Lead Producer"), N("Hamilton Chu"), B,
    H("Producer"), N("Rick Ryan"), B,
    H("Programmers"), N("Chris Butcher"), N("Bernie Freidin"), N("Charlie Gough"), N("Mat Noguchi"), N("Matt Segur"), B,
    H("Additional Programming"), N("Eamon McKenzie"), N("Ben Wallace"), B,
    H("Art Director"), N("Marcus Lehto"), B,
    H("Assistant Art Lead"), N("Steve Abeyta"), B,
    H("Artists"), N("Eric Arroyo"), N("Chris Barrett"), N("Mark Bernal"), N("David Dunn"), N("Chris Hughes"), N("Chris Lee"), N("Robert McLees"), N("Stephen Okasaki"),
    N("Paul Russel"), N("Shi Kai Wang"), N("Michael Wu"), B,
    H("Additional Art"), N("Brian Schultz"), B,
    H("Lead Designer"), N("John Howard"), B,
    H("Designers"), N("Paul Bertone"), N("Tyson Green"), N("Jaime Griesemer"), N("Dan Orzulak"), B,
    H("Additional Writing"), N("Brannon Boren"), N("Matt Soell"), N("Eric Trautmann"), B,
    H("Multiplayer Project Lead"), N("Michael Evans"), B,
    H("Multiplayer Programmers"), N("Adrian Perez"), N("Stefan Sinclair"), B,
    H("Multiplayer Lead Designer"), N("Hardy LeBel"), B,
    H("Multiplayer Artists"), N("Chris Carney"), N("Peter Marks"), N("Derrick Moore"), N("Stephen Okasaki"), B,
    H("Director of Cinematics"), N("Joseph Staten"), B,
    H("Cinematic Artists"), N("Steve Abeyta"), N("Paul Clift"), N("Adam Crockett"), N("Lorraine McLees"), N("Stephen Okasaki"), B,
    H("Storyboard Artist"), N("Lee Wilson"), B,
    H("Matte and Concept Artist"), N("Craig Mullins"), B,
    H("Audio Lead, Sound Design & Original Music"), N("Martin O'Donnell"), B,
    H("Sound Designer"), N("Jay Weinland"), B,
    H("Additional Music"), N("Michael Salvatori"), B,
    H("Additional Sound"), N("Adam Tewes"), B,
    H("User Interface Lead"), N("Max Hoberman"), B,
    H("User Interface Designer"), N("David Candland"), B,
    H("User Interface Programmer"), N("Stefan Sinclair"), B,
    H("Test Manager"), N("Harold Ryan"), B,
    H("Test Leads"), N("Curtis Creamer"), N("Ryan Hylland"), B,
    H("User Testing Lead"), N("Keith Steury"), B,
    H("Testers"), N("Chris Chamberlain"), N("Mike Cody"), N("Chuck Cooper"), N("Erik Davis"), N("John Frey"), N("Rick Lockyear"), N("Paul Pedersen"), N("Zach Russell"),
    N("Matthew Shimabuku"), N("Luke Timmins"), N("Jeff Wilson"), N("Roger Wolfson"), N("Jeff Kafer"), N("Todd Schultz"), B,
    H("Voice Talent"), N("Cortana: Jen Taylor"), N("Captain Keyes: Pete Stacker"), N("343 Guilty Spark: Tim Dadabo"), N("The Master Chief: Steve Downes"),
    N("Foe Hammer: Tawnya Pettiford-Waites"), N("Sgt. Johnson: David Scully"), N("Pvt. Bisenti: Mike Madeoy"), N("Pvt. Mendoza: Mark Dias"),
    N("Pvt. Jenkins: Chris Wicklund"), N("Pvt. Chips Dubbo: Andrew McKaige"), B,
    H("Addtional Voices:"), N("Ken Boynton"), N("Todd Licea"), N("Jeff Steitzer"), N("Brian Morden"), N("And the Bungie Auxiliary Players"), B,
    H("Damage and Spin"), N("Matt Soell"), B,
    H("Draft Dodgers"), N("Pete Demoreuille"), N("Tom Gioconda"), N("Joshua Grass"), N("Jason Major"), N("Juan Ramirez"), N("Bob Settles"), B,
    H("Executive Producer"), N("Alexander Seropian"), B,
    H("Product Manager"), N("Steve Fowler"), B,
    H("Product Planner"), N("Jon Kimmich"), B,
    H("Localization Lead"), N("Ji Hong"), B,
    H("Halo Manual"), N("Writer: Keith Cirillo"), N("Editor: Tom Brush"), N("Print Artist: Karin Jaques"), B,
    H("Special Thanks"), N("Jule Zuccotti"), N("Ed Fries"), N("Stuart Moulder"), N("Peter Parsons"), N("Chris Cocks"), N("Matt Gradwohl"), N("Michael Sartain"),
    N("Mark Thomas"), N("Jonathan Sposato"), N("Vic Bonilla"), N("Miguel Chavez"), N("Claude Errera"), N("And all Bungie fans new and old"), B,
    H("Personal Thanks"), N("Hamilton - Sandy&Chibi"), N("Marcus - Lynn&kids I'm back!"), N("M. Soell - All hippos worldwide"), N("Shiek - Ba Ma Guh, Laurel G."),
    N("Marty - Marcie-last crunch!!"), N("Adrian - stage3,314 Spahr,2DX"), N("Tyson - The r.net and RHL gang"), N("Butcher - Neen Watering Hole"),
    N("Adam - AprilD ShaneD GregO"), N("Chris L. - minivan+redbriefedBB"), N("Hardy - All my family/friends"), N("Tom - The guys from NoVA"),
    N("Bernie - lil M+Sha sushi2nite"), N("David C. - Marcy & all the kids"), N("Mat - No more bloody eyes!"), N("Michael - Erika Hall"),
    N("Paul P. - Laura Drevecky"), N("M. Cody - Betsy & Monkey"), N("Stefan - God, 48th&VanDorn KFC"), N("Joseph - Susan Lusty (&then?)"),
    N("Carney - ma9: it has begun..."), N("Jay - HDT you rock!"), N("Erik - Christine&FatboySlim"), N("M. Wu - Liz and Leia"), N("Paul R. - Keely, Mom & Dad"),
    N("Chucky - Weedmonkeys free AK!"), N("Steve A. - Swetta, Mom & Dad"), N("Luke - Rachel, Mom and Dad"), N("Dave D. - BP,Bean,and Pauls"),
    N("Lorraine - 4 lettin me join in"), N("John - ConDev"), N("Alex - Laura"), N("Matt - the army"), N("Rick - Sandy,Nathan&Celina"), N("Zach - 1st one, Mom & Dad"),
    N("Eric A. - Joy's love & support"), N("John F. - Kate, M&D, the girls"), N("Chris B. - Jody, Brooklyn"), N("Jaime - Meg, Bugs and the BB's"),
    N("Ryan - MPlayers, Fans, Guz"), N("R. McLees - Family (new and old)"), N("P. Bertone - Family, Marta & Max"), N("B. Wallace - Milo, Castle Argh"), B, B,
#endif
    /* the port's closing notices: one Licences block at the very end (Gouache + Scholar, 2026-11-07, #74), each component two to four lines: name, holder, licence. Licence names only where the
     * LICENSE file states them; John Brooks is permission, not a licence. The Xbox movie ends on its middleware line (Bink, left out above), so ours go last too. MP-only libraries are gated
     * so the campaign ELF has no Mbed TLS line; the lines that point at a file on the disc wait for DCE_LICENSES_TXT (the generator that writes LICENSES.TXT lands in the same image). */
    H("Licences"), B,
    N("KallistiOS"), N("(c) 1997-2024 KallistiOS Contributors"), N("KOS License (BSD)"), B,
    N("SH4ZAM"), N("(c) 2025, 2026 Falco Girgis"), N("and SH4ZAM Contributors, MIT License"), B,
    N("KOSMOS Maths"), N("(c) 2026 Jilted Valkyrie"), N("MIT License"), B,
    N("mkdcdisc"), N("(c) 2022-2026 Simulant"), N("and contributors, MIT License"), B,   /* one line "... Simulant and contributors" is 279 px, the column 266 */
    N("newlib"), N("BSD-style notices"), B,
    N("SH4DER-PVR"), N("(Energy Sword/Hologram Glow)"), N("Copyright (c) 2026 Jilted Valkyrie"), N("Collaborator: cypressru"),   /* one library credit (2026-11-27: SH4DOW-DC is part of SH4DER-PVR, no line of its own) */
#if DCE_LICENSES_TXT
    N("Attribution licence, text on the disc"),
#endif
    B,
    N("HACC (Holly ACC2)"), N("(Bloom)"), N("Copyright (c) 2026 Jilted Valkyrie,"),
    N("under its LICENSE, text in the"), N("source repository"),
    N("(not MIT; complete-repository"),
    N("distribution, not sold standalone)"),
    B,
#if MW_DOSSIER_SAIRA   /* F-DOSSIER-SAIRA-DISC: the typeface licence rolls only when the typeface ships (see the Typeface block above) */
    N("Saira Semi Condensed"), N("(c) 2016 The Saira Project Authors"), N("SIL Open Font License 1.1"), B,
#endif
    N("Mbed TLS"), N("The Mbed TLS Contributors"), N("Apache License 2.0"), B,   /* the same roll on every disc (2026-11-27: consistent, not separate): the networking libraries are named on the campaign discs too */
    N("Monocypher"), N("(c) 2017-2020 Loup Vaillant"), N("BSD 2-Clause License"), B,   /* holder: monocypher.c:14 */
    N("KCP"), N("(c) 2017 Lin Wei"), N("MIT License"), B,
    N("OpenCE, ChupathingyCE"), N("GNU AGPL 3.0, GNU GPL 3.0"),
#if MP_CHUPATHINGY && DCE_LICENSES_TXT   /* the one pointer that is a statement about THIS disc: only the online disc carries the source (AGPL) */
    N("Source: see SOURCE.TXT on the disc"),
#endif
    B,
    N("World Series shadows"), N("Written by John Brooks"), N("Copyright 2000 Blue Shift, Inc."), N("Used with permission"), B,
    N("Dreamcast port code"),
#if MP_CHUPATHINGY
    N("This online disc as a whole:"), N("GNU AGPL 3.0, source on the disc"),
#else
    N("(c) 2026 Jilted Valkyrie, MIT License"),
#endif
#if DCE_LICENSES_TXT
    B, N("Full licence texts:"), N("LICENSES.TXT on the disc"),   /* one line is 290 px, the column 266 */
#endif
};
const unsigned credits_line_count = sizeof(credits_lines) / sizeof(credits_lines[0]);
