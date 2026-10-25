#ifndef OUTPOST_CODEX_H
#define OUTPOST_CODEX_H
/* OUTPOST's codex cards: the 20 recruitable bots and the reward entry (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no roster and no characters like these; every name, place and line
 * is original, set in 2554 under docs/plans/OUTPOST.md and the story bible; no canon person is a character). Data only, portable C, host tested by tests/outpost_codex_test.c.
 *
 * One card per roster id (src/outpost_persona.h): ids 0 to 2 are the three main companions and read their card from firefight_bots.h (ffb_people[]), the other 18 are the rows
 * here. The fields are the same eight as ffb_person_t, in the same order, so the CODEX page shows one shape for all of them. ocx_card() hands out one card whatever the id.
 *
 * Canon kept: Reach appears only as a place survivors came from, no colony is named, the war is over, the Chief is missing, no armour or model is named (the suits are "kit"),
 * the volunteers are adults. Links to the wider story are mentions: the ring (some marines survived it with the Chief), the first SPARTAN-IV class and Palmer's year (a woman who
 * trained recruits), and the rumour that the Office holds the woman who built the first Spartans (never confirmed, said once). */
#include "firefight_bots.h"
#include "outpost_persona.h"

typedef struct {
    const char *full;
    uint8_t age;
    const char *rank_role, *hometown, *relationship, *driving, *saying, *fight_tell, *backstory, *namesake;
} ocx_card_t;

#define OCX_CARDS 21
static const ocx_card_t ocx_cards[OCX_CARDS] = {
    [3] = {   /* FLINT */
        "Ansel Brandt", 37,
        "Staff Sergeant grade. Marksman: the squad's long eye.", "Ostra Bluff, a salt-flat town.",
        "A brother, Teo, runs the family salt works; they trade a postcard a month.", "Refuses to drive. Wants a high place and a clear line.",
        "One shot, one word.", "Takes the farthest firing spot and names each target before he fires; goes quiet when the squad is rushed.",
        "Fourteen years a marine designated marksman. After the war he held a signal relay on the Salt Pan alone for five months with a rifle and a crate of ration tins, because nobody had told him to stop. The survey found him there and he asked to join, to stand somewhere that mattered. He counts his breaths, keeps a pebble of salt in his pocket and fears being the last one watching. He heard the ring's last landing on that relay and sat up all night; he has never said why.",
        "Flint is the stone struck for the first spark: early people knapped it into blades and knives and made fire from it with steel. It does one thing, with patience, and a good spark is not wasted. So FLINT waits, strikes once and moves on.",
    },
    [4] = {   /* SALVE */
        "Marit Okonkwo", 31,
        "Sergeant grade. Combat medic: heads for the downed first.", "Orrin Ford, a river port.",
        "A mother who still runs the clinic she grew up in; they speak on the first of every month.", "Drives only when nobody else can and then calmly, like a bus.",
        "Breathe. Then we move.", "Crosses open ground to reach a downed friend, says it is nothing, and reloads while she works.",
        "A clinic nurse's daughter, a corpsman at nineteen, nine years of field medicine before the program wanted medics who could also hold a line. She was found at the Low Cairn infirmary, still working a night shift for miners who had no other doctor. She hums while she stitches, keeps boiled sweets for the frightened and fears the day her hands shake. She does not talk about the ring; she says she treated people who were.",
        "Salve is the ointment rubbed into a wound: the oldest medicine is a balm and a steady hand, and the word is also what a person does to a hurt feeling. So SALVE soothes, mends and does not make a fuss of it.",
    },
    [5] = {   /* TORQUE */
        "Calder Voss", 29,
        "Corporal grade. Driver: the best hands on any wheel.", "Dunmere Yards, a rail town.",
        "Sister Ines, a freight pilot, who beats him at cards by post.", "Loves to drive. Calls a crash \"a bump\".",
        "It's only a bump.", "Takes the wheel before anyone asks and runs the squad where it needs to be, whatever is in the way.",
        "A hauler's son who drove his first truck at eleven and a transport at nineteen. He was found at the Kestrel Yard motor pool, rebuilding a dead gantry crane for fun, and joined because a Spartan's kit would let him carry more than a crane. He talks to every engine, sings badly and fears a vehicle he cannot fix. He says he once drove a column through a burning pass in the war and will not say more.",
        "Torque is the twist that turns a wheel: the force that does the work while the engine only makes noise. A torque wrench keeps a bolt from being too tight or too loose. So TORQUE turns things the right amount, usually straight through the problem.",
    },
    [6] = {   /* SLOE */
        "Bethan Achterberg", 26,
        "Private grade. Runner: flanks, melees and never stands still.", "Harrow Fen, a peat-cutting village.",
        "None close; the village was emptied in the war, and she writes to its old schoolteacher.", "Drives if nobody else will, fast and with the window down.",
        "Moving is living.", "Circles the squad, hits the flank hard and comes back before the enemy has finished turning.",
        "She volunteered at twenty-four, trained by an instructor who was in the first Spartan class, a woman she calls \"Palmer's year\" and will not say more about. She was found at the Salt Pan relay, running supplies between posts on foot because the trucks were gone. She cannot sit through a briefing, knots her bootlaces twice and is afraid of standing in the open waiting. She plays board games as she fights: fast and to win.",
        "A sloe is the small bitter blackthorn berry: it is hard and tart, grows wild on thorn bushes and is picked after the first frost to make something sweet. So SLOE is sharp, prickly and quick, and better for being left out in the cold.",
    },
    [7] = {   /* HASP */
        "Dario Lindqvist", 33,
        "Sergeant grade. Breacher: opens the door and goes first.", "Mattock Quay, a fishing town.",
        "A husband of six years, Emeka, who runs a bakery and sends bread by every courier.", "Drives if nobody else will and tends to treat the road as a suggestion.",
        "Doors are for opening.", "Pushes close with the shotgun, whistles through the fight and is bad at holding still when told to wait.",
        "A harbour pilot's apprentice before the war and a Marine breacher during it, with a laugh people hear across the deck. He was found at the Varga Ring, shoring up a collapsed hatch with his shoulder while the refinery crew got out, and then asked who else needed a door opened. He cooks for the whole mess, sings off key and fears being the one who waits outside when others go in.",
        "A hasp is the hinged metal strap that fastens a door or a chest to its staple, the part a padlock goes through. It holds a thing shut until somebody chooses to open it. So HASP is the opposite of what he looks like: he is the man who decides when the door opens.",
    },
    [8] = {   /* LANTERN */
        "Ilse Marchetti", 27,
        "Private grade. Scout: spots and marks for the squad.", "Rue Terrace, a hill town with lit streets.",
        "A twin, Anselm, a lamplighter's clerk; she sends him a star chart every season.", "Refuses to drive: she does not like the dark window ahead of her.",
        "I can see it. Do you?", "Marks the enemy for the squad, whispers when it is dark and sticks close to anyone with a light.",
        "A town surveyor's apprentice and a lookout in the fleet. She was found at the Dead Light, sitting alone in a ring of lamps she had lit herself, and asked to join if she could bring the lamps. She is brave in daylight, afraid of the dark and says so cheerfully, which the squad finds braver. She knows the name of every star over the debris field and keeps a notebook of the ones she lost.",
        "A lantern is a light carried by hand so that someone can see ahead: the lamp of the watchman, the ferryman and the one who goes first into the cellar. It does not drive the dark away, only a few steps of it. So LANTERN shows the way and stays near the one she lights.",
    },
    [9] = {   /* BRIGAND */
        "Ruben Okafor", 36,
        "Sergeant grade. Demolitions: grenades first, plans second.", "Skerry Cove, a smugglers' harbour.",
        "Three half-sisters who think he sells insurance; he has not corrected them.", "Drives if nobody else will, and then to the nearest explosion.",
        "What's the worst that happens?", "Opens with a grenade, laughs at his own plan and always has a second charge in a pocket he did not mention.",
        "A cargo handler who drifted into demolition work in the war and was good enough to be kept. He was found at Purgatory, still working a line of charges he had laid to hold a pass for the evacuation, and complained that nobody had asked him first. He cheats at cards and knows it, tells tall stories about the war and fears the one charge that does not go. He claims he served within sight of the Chief; nobody can prove it, and nobody has caught him in a lie yet.",
        "A brigand is a robber of the mountain road, and a figure of legend: the outlaw who steals from the rich and boasts about it. Stories always give him a laugh and a good reason. So BRIGAND steals the enemy's afternoon and enjoys it.",
    },
    [10] = {   /* TALLOW */
        "Nessa Ferreira-Boyd", 30,
        "Sergeant grade. Engineer: refills the ammo, fixes the vehicles.", "Candlewick Row, a chandler's quarter.",
        "A grandmother, Oda, who taught her to fix everything; they trade repair tips.", "Loves to drive, and talks the engine through every hill.",
        "Everything has a good reason to break.", "Stays behind the line with a toolkit, fixes what the squad breaks and gets a surprised look when it is shot at.",
        "A chandler's granddaughter and a vehicle mechanic, then a combat engineer. She was found at Landfall, patching the drop zone's last generator with wire and tape, and joined because the program had better generators. She talks to machines as to old friends, gives every tool a name and fears the day nothing she can fix is left. She reads manuals for fun and has read the same manual four times.",
        "Tallow is rendered animal fat: it was candles, lamp oil, soap and the grease that kept axles from squealing. It is the plain, humble stuff that keeps a household running and a wheel turning. So TALLOW keeps things going, quietly, and smells faintly of the workshop.",
    },
    [11] = {   /* GANTRY */
        "Tomasz Idowu", 44,
        "Master Sergeant grade. Turret man: loud and loyal.", "Dray Lock, a canal junction.",
        "A grown son, Pavel, a surveyor; they argue about football by letter.", "Drives if nobody else will; would rather ride the gun.",
        "Give me a mount and a reason.", "Climbs into any turret that exists, keeps up a running commentary and never leaves a post the squad needs.",
        "Twenty years in the Marines and most of them on a gun, from tank commander to a turret crew leader. He was found at Purgatory, standing watch over a wrecked mount with the barrel still warm, refusing to leave until he was relieved. He is loud, loyal and has never once left a friend behind. He fears being given a desk and keeps a dog-eared photo of the gun crew he came up with. He talks about the ring in the present tense.",
        "A gantry is the tall frame that carries a crane or a launch gantry: it holds the heavy thing up while others do the work beneath. So GANTRY is the frame the squad hangs its fight on: tall, loud and steady.",
    },
    [12] = {   /* BISCUIT */
        "Percy Nakamura-Hale", 28,
        "Private first class grade. Marksman and mess cook.", "Fenwick Close, a market town.",
        "A large family: eight siblings, a table that seats twelve, a mother who writes weekly.", "Drives if nobody else will; has a sack of rations in every seat.",
        "Everything is better with food.", "Shoots calmly from behind cover, passes biscuits to the wounded and cheers every kill aloud.",
        "A baker's fourth child, drafted into the fleet's galley and then into the line when they found he could shoot. He was found at the Varga Ring, feeding forty stranded refinery workers from a field stove, and was told afterwards to bring the stove. He brings snacks to every briefing, remembers everyone's tea order and fears an empty larder. He is the one who wrote the platoon's first newsletter, which was entirely recipes.",
        "A biscuit was a ship's food: twice-baked hard bread that would keep for a voyage and break a tooth. It is the plain thing that carries a crew through a long trip. So BISCUIT is sturdy, filling and always in somebody's pocket.",
    },
    [13] = {   /* HOLLER */
        "Cass Alderidge", 32,
        "Corporal grade. Gunner: turret and noise.", "Wren's Landing, a hill farm.",
        "A wife, Maribel, and a small daughter, Pia, who has a tiny toy turret.", "Drives if nobody else will; narrates every turn out loud.",
        "Call it out, call it out!", "Shouts every call-out, fires in long loud bursts from the nearest turret and is hoarse by wave six.",
        "A farm hand's son and a loud boy, Marine at eighteen and a gun crew's loudest voice since. He was found at Kestrel Yard, calling directions to a crane crew in a gale with no radio and no end of voice. He fears being quiet at the wrong moment and hums when he cannot shout. He says a sergeant from the ring taught him that a plan nobody hears is not a plan.",
        "To holler is to call across a distance: the old farm call from the field to the house, the shout that carries over a valley. It is a signal that everyone, near and far, knows how to answer. So HOLLER calls it out, and the squad answers.",
    },
    [14] = {   /* SPUD */
        "Wendell Pruitt", 22,
        "Private grade. Driver: green and thrilled.", "Tuck Hollow, an orchard farm.",
        "His whole family: parents, two older brothers and a dog, Crumb.", "Loves to drive. Is not yet good at it, and is thrilled anyway.",
        "Can I go next?", "Volunteers for every job, asks questions during the fight and apologises to the enemy when he misses.",
        "The youngest on the roster and the newest to the war: a farmhand who joined the day the program opened its doors to anyone with a steady pulse. He was found at Landfall, driving a farm tractor through a firefight because it was the only vehicle that worked. He has never been in a real fight before this one and says so to anyone who asks. He writes home on every page and fears his brothers will think he did not try.",
        "A spud is the potato, and also the short-handled spade used to dig one: the root crop that fed whole armies on long marches and wars. It is plain, forgiving and keeps. So SPUD is the new recruit who will grow into a lot more than he looks.",
    },
    [15] = {   /* MOTHBALL */
        "Aldous Fennimore", 58,
        "Gunnery Sergeant grade. Marksman, retired and recalled.", "Ravenscar Dock, a whaling harbour.",
        "A widow, Hester, remembered in a pocket photograph; a granddaughter writes to him.", "Refuses to drive: he is slow, careful and has opinions about road speed.",
        "Slow is smooth. Smooth is fast.", "Takes the quietest spot, fires rarely and lets the squad forget he is there until a target drops.",
        "Thirty-four years in the Marines, retired once and recalled twice. He was one of the marines who got off the ring, and he talks about it only when someone asks the right question, which is hardly ever. He was found at the Salt Pan, resting on a wall with a rifle across his knees and his hat over his eyes. He folds his clothes, hates being rushed and fears being too old to be useful.",
        "A mothball is the camphor ball that keeps cloth safe in a chest through the years: it is put away, left alone and found whole when the box is opened again. So MOTHBALL has been kept for a long time, and is still good.",
    },
    [16] = {   /* NAILS */
        "Torben Aiello", 35,
        "Sergeant grade. ODST type: does not retreat.", "Black Quarry, a mining depot.",
        "A brother, Mads, lost in the war; a sister, Karin, who writes monthly.", "Drives if nobody else will; treats the vehicle like a drop pod.",
        "Hard as nails.", "Walks straight at the enemy with a shotgun, takes every hit and does not fall back until told twice.",
        "Eleven years in a drop-and-hit unit; a man who has been dropped out of the sky onto hostile ground more times than he counts. He was found at the Varga Ring, holding a breach alone after the squad fell back and not noticing they had gone. He was among those who landed at the ring's last hour, and he does not discuss it. He fears falling back, always has a pocketful of nails and says the real thing that frightens him is a quiet landing.",
        "Hard as nails is the old saying: a nail is driven in and stays, and a bent one is hammered straight and used again. It is a small, tough thing that holds a house together. So NAILS holds where he is put, bent or not.",
    },
    [17] = {   /* PAPER */
        "Rosalind Teague-Ng", 41,
        "Staff Sergeant grade. Medic who writes everything down.", "Quillon Park, a university town.",
        "A husband who teaches and two sons who send drawings of the war; she answers them in print.", "Drives if nobody else will, with a clipboard on the dash.",
        "Write it down.", "Writes in a small notebook between patients, labels every wound by number and revives the squad in order.",
        "A hospital records clerk who became a corpsman in the war and has kept a tally of every patient since. She was found at the Low Cairn infirmary, filing the mine's old patient records into boxes before it closed. She writes everything down: the names, the times, the small jokes. She fears being the last to know and keeps three notebooks. She says the best medicine is a good record, a steady hand and a hot drink.",
        "Paper is the plain flat stuff of letters, records and maps: it keeps what was said when nobody remembers. A fresh sheet is a promise and a crumpled one a story. So PAPER writes it down, and the squad is remembered.",
    },
    [18] = {   /* JUNEBUG */
        "Odalys Quintero-Reid", 24,
        "Corporal grade. Runner: small, fast, loves flares.", "Skylark Mesa, a desert launch town.",
        "A grandfather who built the first launch ramp; she sends him a pressed flower from every site.", "Drives if nobody else will; likes anything that goes fast and has a flare gun.",
        "Fast, fast, fast.", "Streaks across open ground to a better position, fires a flare and has already moved before it lands.",
        "A small, fast marine from a launch town, the best sprinter in her company and the worst at sitting still. She was found at the Dead Light, running a line of signal flares across a dark field so a lost patrol could find its way home. She keeps one lit flare in her pocket for luck. She is not afraid of anything she can outrun, and is afraid of being caught in a corner. She says she listened to the ring's survivors on the radio and ran for the recruiting hall the same week.",
        "A junebug is the big bright beetle that bumps against the screen on a warm night in early summer: shiny, noisy and always heading for the nearest light. Children catch them in jars. So JUNEBUG goes straight to the glow, glitters and hums.",
    },
    [19] = {   /* CINDER */
        "Marisol Tanaka-Wren", 34,
        "Sergeant grade. ODST type: grins before every launch.", "Ember Flats, a smelter town.",
        "A younger brother, Ko, who works the smelter; they argue about her haircut.", "Drives if nobody else will; treats it as a pod drop with wheels.",
        "Something will burn.", "Grins, shoulders the launcher, calls the shot and counts the seconds out loud.",
        "A smelter hand's daughter who joined a drop-and-hit unit at nineteen and has jumped everywhere since. She was found at the Dead Light, setting fire to a Covenant remnant's supply stack with a flare and a joke about marshmallows. She laughs at danger, sings to rockets and fears one thing: being sent home. She keeps a pot of coals in her kit because cold hands make a bad shot. She says she listened to the stories of the ring and wanted to be in one.",
        "A cinder is the glowing remnant of a fire, small and red, that keeps its heat long after the flame has gone. A dropped cinder can start a larger fire than the one it came from. So CINDER stays warm, small and dangerous, and is best handled with care.",
    },
    [20] = {   /* CHIEF (SIM) */
        "Combat simulation", 0,
        "SIMULATION. Built from the Chief's recorded engagements.", "Not applicable. A training simulation.",
        "Run by the outpost's range AI under the commander; answers to no one.", "Drives only as recorded.",
        "(It does not speak.)", "Replays the recorded fights at full speed: steady aim, no wasted movement, and no words.",
        "When TERMINUS fell, the platform's old crew-training core came back online. The program office had asked the outpost for a pilot, and the range AI rebuilt a fireteam member from the Navy's records of the Chief's engagements: where he stood, when he moved, what he picked up. It is a record, not the man. The Chief is missing, and the simulation does not pretend otherwise. It speaks to nobody and is switched off when the run ends.",
        "SIM is short for simulation. Training simulations built from recorded scans and records are old practice, and an AI that can rebuild a place can rebuild a method. This one is a pilot, and the outpost does not yet know how far it can be trusted.",
    },
};

/* One card, whatever the id: the three main companions' from ffb_people[] (their card text lives with their lines), the rest from ocx_cards[]. Returns 0 for a bad id. */
static inline int ocx_card(int id, ocx_card_t *out) {
    if (id < 0 || id >= OCX_CARDS) return 0;
    if (id < FFB_BOTS) {
        const ffb_person_t *p = &ffb_people[id];
        *out = (ocx_card_t){ p->full, p->age, p->rank_role, p->hometown, p->relationship, p->driving, p->saying, p->fight_tell, p->backstory, p->namesake };
        return 1;
    }
    *out = ocx_cards[id];
    return 1;
}

/* The reward entry's public text (OUTPOST.md 3.4 / O11): said once when TERMINUS is cleared for the first time, and on the roster entry while it is locked. Nothing about the
 * man or his gear beyond what the story says: a combat simulation built from recorded engagements. 34 characters at most a line (the reader's column). */
static const char *const ocx_sim_unlock[] = {
    "TERMINUS HELD.",
    "THE RANGE AI REPORTS:",
    "THE SIMULATOR CORE IS ONLINE.",
    "THE OFFICE WANTED A PILOT:",
    "A COMBAT SIMULATION BUILT FROM",
    "THE CHIEF'S RECORDED",
    "ENGAGEMENTS.",
    "IT IS A RECORD, NOT THE MAN.",
    "IT JOINS THE ROSTER AS:",
    "CHIEF (SIM).",
};
#define OCX_SIM_UNLOCK_LINES ((int)(sizeof(ocx_sim_unlock) / sizeof(ocx_sim_unlock[0])))
/* shown on the locked roster entry (the silhouette's hint) and in the codex while the card is hidden */
#define OCX_SIM_LOCKED_HINT "CLEAR TERMINUS TO BRING IT ONLINE."
#define OCX_SIM_NAME "CHIEF (SIM)"
#endif
