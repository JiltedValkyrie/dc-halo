/* The lines of the credits roll (src/credits.h). First the Dreamcast port's own credits (the names the user gave, 2026-10-22), then Halo's credits as the
 * original credits movie shows them (bink/credits.bik on the Xbox disc, attract_mode.c:222 game_end_credits_start), transcribed from its frames in order and
 * spelling, its one typo ("Addtional Voices:") included. Left out: the movie's closing "Bink Video (c)1997-2001 by RAD Game Tools, Inc." line (no Bink
 * video plays here). ASCII only (the HUD font). */
#include "credits.h"

#define H(s) { CREDITS_HEADER, s }
#define N(s) { CREDITS_NAME, s }
#define B { CREDITS_BLANK, "" }

const credits_line_t credits_lines[] = {
    /* the Dreamcast port */
    H("Dreamcast Port"), N("Jilted Valkyrie (X@JiltedValkyrie)"), B,
    H("Testers"), N("Falco Girgis (X@falco_girgis)"), N("Sega Guru (X@thesegaguru)"), B,
    H("Dreamcast Maths Library"), N("SH4ZAM by Falco Girgis"), B,
    H("Dreamcast SDK"), N("KallistiOS"), N("Megan Potter, Lawrence Sebald"), N("and the KallistiOS contributors"), B,
    H("Dreamcast Disc Tool"), N("mkdcdisc"), N("Luke Benstead (Simulant)"), N("and the mkdcdisc contributors"), B,
    H("Shadow Technique"), N("John Brooks"), N("World Series 2K2 renderer"), N("Used with permission"), B,
    H("Halo Reference"), N("OpenCE by the OpenCE team"), N("bnunu and punpckhdq (halo)"), N("Invader by SnowyMouse and Kavawuvi"), N("Halo 64 by Jack Tulli"), B,
    H("Tools"), N("Blender"), N("Blender MCP Server"), N("FFmpeg"), N("Python"), N("Demul"), N("Claude Max"), N("ChatGPT Pro"), N("PaintShop Pro"), N("MS Paint"),
    N("VScode"), B,
    H("Special Thank You"), N("John Brooks (X@JBrooksBSI)"), N("Jack Tulli (X@JackTullnation)"), N("The OpenCE team"), N("SnowyMouse and the Invader team"), N("The KallistiOS team"), N("Luke Benstead and the Simulant team"), N("Coffee"), B, B, B,
    /* Halo: Combat Evolved (credits.bik) */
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
    /* the port's own closing notices: the Xbox movie ends on its middleware line (Bink, left out above), so ours go last too */
    N("SH4ZAM (c) 2025, 2026"), N("Falco Girgis, MIT License"), B,
    N("World Series 2K2 renderer"), N("(c) 2000 Blue Shift, Inc."), N("Used with permission by John Brooks"),
};
const unsigned credits_line_count = sizeof(credits_lines) / sizeof(credits_lines[0]);
