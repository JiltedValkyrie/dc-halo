/* FIREFIGHT's bot characters and what they say (docs/archive/firefight/FIREFIGHT_BOTS.md is the bible). DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots and no chat; the characters, the names and every
 * line are original. Data only (strings in rodata); src/firefight_chat.h picks and shows them, host tested by tests/firefight_chat_test.c.
 * Bot 1..3 = players 2..4: REEF (Blue), KILN (Red), QUILL (White). A line is at most FFB_LINE_MAX characters of printable ASCII (the test measures every one against the panel). Event situations have
 * 8 variants per bot, reply situations 6; unused slots are NULL. To add a line, put it in the bot's row; to add a situation, add it to the enum and a row for each bot. */
#ifndef DCE_FIREFIGHT_BOTS_H
#define DCE_FIREFIGHT_BOTS_H

#include <stdint.h>

#define FFB_BOTS 3
#define FFB_VARIANTS 8
#define FFB_LINE_MAX 38

/* what is going on (events), then the answers to what the player said (replies) */
typedef enum {
    FFC_S_KILL, FFC_S_HEADSHOT, FFC_S_MULTIKILL, FFC_S_BIG_ENEMY, FFC_S_CARRIER, FFC_S_WAVE_START, FFC_S_WAVE_CLEAR, FFC_S_WAVE_10,
    FFC_S_PLAYER_LOW, FFC_S_PLAYER_DOWN, FFC_S_REVIVING, FFC_S_GOT_REVIVED, FFC_S_BOT_DOWN, FFC_S_BOT_REVIVED, FFC_S_FRIENDLY_FIRE,
    FFC_S_PICKUP, FFC_S_AMMO_OUT, FFC_S_IDLE, FFC_S_GAME_OVER, FFC_S_VICTORY,
    FFC_S_V_OFFER, FFC_S_V_GET_IN, FFC_S_V_HOLD_ON, FFC_S_V_REFUSE, FFC_S_V_NICE_SHOT, FFC_S_V_CRASH, FFC_S_V_ABANDON,   /* a vehicle is in the arena (only said then) */
    FFC_S_EVENTS,   /* the event situations end here */
    FFC_S_R_FOLLOW_TIGHT = FFC_S_EVENTS, FFC_S_R_COVER, FFC_S_R_AWAY, FFC_S_R_HELP, FFC_S_R_ATTACK, FFC_S_R_HOLD, FFC_S_R_FOLLOW, FFC_S_R_AMMO, FFC_S_R_WEAPON,
    FFC_S_R_THANKS, FFC_S_R_SORRY, FFC_S_R_NICE, FFC_S_R_WTF, FFC_S_R_LOL, FFC_S_R_HI, FFC_S_R_WHO, FFC_S_R_UNKNOWN, FFC_S_R_DRIVE, FFC_S_R_GET_IN, FFC_S_R_GUNNER, FFC_S_R_STOP, FFC_S_R_GET_OUT,
    FFC_S_COUNT
} ffc_situation_t;

/* the driving trait (docs/archive/firefight/FIREFIGHT_BOTS.md): who takes the wheel */
enum { FFB_PREF_LOVES, FFB_PREF_IF_NOBODY, FFB_PREF_REFUSES };   /* loves to drive / drives if nobody else does / refuses and rides the gun */

typedef struct {
    const char *name;        /* the chat name and callsign, static, always the same for the slot */
    const char *full;        /* the full name */
    uint32_t argb;           /* the armour colour: the chat shows the name in it */
    const char *colour;      /* its word: BLUE, RED, WHITE */
    uint8_t talk;            /* how often this bot speaks up: 1 (rarely) .. 4 (always first) */
    uint8_t drive_pref;      /* FFB_DRIVE_*: read by the bot AI when a vehicle is near */
    uint8_t age;
    /* the codex card (docs/archive/firefight/FIREFIGHT_BOTS.md is the same text): short fields, then the backstory, then the namesake. Gender is not a field: it shows in the backstory and the lines. */
    const char *rank_role;
    const char *hometown;
    const char *relationship;
    const char *driving;     /* the driving trait in words */
    const char *saying;      /* a saying the bot uses (from the namesake) */
    const char *fight_tell;  /* how it shows in a fight */
    const char *backstory;   /* experience, why joined, fears, habits, the Chief */
    const char *namesake;    /* what the callsign means in legend, and the trait taken from it */
} ffb_person_t;

static const ffb_person_t ffb_people[FFB_BOTS] = {
    {   /* bot 2, Blue */
        "REEF", "Tamsin Ouko", 0xff4f8cffu, "BLUE", 4, FFB_PREF_LOVES, 34,
        "Sergeant grade. Anchor: holds a point for the squad.", "Tern Landing, a tidal colony.",
        "Engaged to Bram Teague, a tug pilot, who taught her to drive.", "Loves to drive. Takes the wheel first.",
        "Slow water wins.", "Picks a spot and holds it; calls out the hidden and the flanking enemy; lets the fight come to her.",
        "Eleven years as a hull rigger at Kestrel Yard, then four in the fleet, the last as a marine sergeant seconded to the Spartan detachment. The yard shut when the war budget moved and the fleet wanted riggers who could work under fire, so she signed for the pay and the rank. A recruited adult, not raised for this. She hums old sea songs on the comm, names her rifles after ships, jokes when she is frightened and fears silence on the line. She thinks the Chief is the man the rest of them are practising for.",
        "A reef is a living wall built slowly: it stops whatever rushes it and sits hidden under the surface, and old sailors blamed reefs for wrecks the way they blamed sirens for singing ships onto rocks. In the Yidinji story of the Sacred Fish the reef itself is made by a broken warning. So REEF is patient, a barrier that holds, a warner of what is hidden, and a hummer whose tune pulls fire.",
    },
    {   /* bot 3, Red */
        "KILN", "Dov Reznik", 0xffe05050u, "RED", 2, FFB_PREF_IF_NOBODY, 41,
        "Master Sergeant grade. Veteran gunner: the squad's anvil.", "Varga Station, a refinery ring.",
        "Divorced from Mirela. A daughter, Anja, 12, lives with her mother; he writes every week.", "Drives if nobody else will; would rather ride the gun.",
        "Pressure is the point.", "Takes orders literally and finishes them; short hot bursts at close range; stays on the front line.",
        "Eighteen years a Marine gunnery sergeant, on the ring when it fell, then the Spartan program took him as a veteran mentor, an adult in a unit of young ones. He did not want to retire. He counts rounds aloud, chews mints and carries a lopsided clay charm Anja fired at school, which he taps before every wave. He fears being the slow one and fears cracks in his kit. He calls the Chief Chief and means it.",
        "Kilns are where clay is turned into something hard by fire. Potters used to set a little clay figure by the kiln and ask the kiln gods to keep the work from cracking; the old forge gods, Hephaestus and Vulcan, were smiths who made servants of metal; in Jewish folklore a golem of clay obeys the word written into it. So KILN is tempered by pressure, superstitious about breakage, and does exactly what he is told.",
    },
    {   /* bot 4, White */
        "QUILL", "Sorrel Aldana", 0xfff0f0f0u, "WHITE", 3, FFB_PREF_REFUSES, 24,
        "Private grade. Scout and scribe: keeps the squad's log.", "Low Cairn, a mining town.",
        "Girlfriend Pilar Voss, a med tech on Pellam Dock; they write letters.", "Refuses to drive. Rides the gun and is happy there.",
        "I write it down so it happened.", "Keeps close to the squad and hits whatever comes near; never the first to start a long range fight.",
        "A logistics clerk and half a medical degree before the aptitude tests found her; the fleet recruited her and she took it to pay for Pilar's last year. A recruited adult, the newest of the three. She keeps a paper logbook of every wave, quotes numbers, says uh and sorry, whistles when scared and is afraid of falling behind and of deep water. She thinks the Chief is a hero and has said so too often.",
        "The quill is the writer's tool: Thoth and Seshat, the Egyptian patrons of scribes, are the ones who write down and measure what is true, and a scribe's pen was held to carry that duty. A porcupine does not shoot its quills, a myth says it does; they only stick in whatever touches it. So QUILL records everything and counts, and she defends by contact: she does not start it, she finishes it.",
    },
};

static const char *const ffb_say[FFB_BOTS][FFC_S_COUNT][FFB_VARIANTS] = {
    [0] = {   /* REEF: warm, jokes, yard and sailing talk */
        [FFC_S_KILL] = { "Good shooting, Chief.", "That one's off the manifest.", "Tidy work!", "Down she goes.", "Smooth as a weld seam.", "Keep it up, boss.", "One less to scrub off the hull.", "Ha! Nice one." },
        [FFC_S_HEADSHOT] = { "Right between the eyes!", "Headshot! Beautiful.", "Chief, that was art.", "Pop! Lights out.", "Oh that's going on my wall.", "Precision work, boss.", "Right on the rivet.", "Somebody's bunking headless." },
        [FFC_S_MULTIKILL] = { "Triple! Call the yard!", "Mow 'em down, Chief!", "That's a whole row, boss.", "Ha! Strike!", "Look at him go!", "Group discount!", "Three for the price of one.", "Chief's on a roll." },
        [FFC_S_BIG_ENEMY] = { "Big one inbound, Chief!", "Oh, that's a big boy.", "Heads up, large contact!", "Somebody ordered the jumbo.", "Hunter-sized trouble, boss.", "Don't stand still!", "Aim low, shield or no shield.", "Okay okay okay... big." },
        [FFC_S_CARRIER] = { "Carrier! Pop it from range!", "Pods about to burst, Chief!", "Don't let it near us!", "Shoot the balloon, boss!", "That thing's full of surprises.", "Bad idea to hug that one.", "Back up! Back up!", "Pop it, then run." },
        [FFC_S_WAVE_START] = { "Here they come, Chief.", "New wave. Let's have fun.", "Visitors! Put the kettle on.", "Wave's up. Keep sharp.", "Another round, boss.", "Showtime.", "Stay loose, folks.", "Hello again, trouble." },
        [FFC_S_WAVE_CLEAR] = { "Wave cleared! Nice teamwork.", "And that's a wrap, folks.", "Everyone in one piece?", "Breather time, Chief.", "Good work out there.", "Quick reload, crew.", "We did that.", "Catch your breath, boss." },
        [FFC_S_WAVE_10] = { "Oh, that's everything at once.", "Final wave! Make it count!", "Chief, they brought friends.", "Last dance, folks.", "Wow. That's a lot of them.", "This is the big one.", "No fancy stuff, just shoot.", "See you on the other side!" },
        [FFC_S_PLAYER_LOW] = { "Chief, you're hurting! Fall back!", "Health's low, boss!", "Get behind me!", "You're red, Chief!", "Find cover, find a kit!", "I got you, just hang on.", "Easy now, breathe.", "Don't be a hero. Be a smart one." },
        [FFC_S_PLAYER_DOWN] = { "Chief's down! Chief's down!", "No no no, hang on, boss!", "Coming to you!", "Hold on, I'm on my way!", "Cover me, I'm going in!", "Stay with me, Chief!", "Not today, boss!", "Hold tight!" },
        [FFC_S_REVIVING] = { "Hold still, patching you up.", "Almost there, boss.", "Stitching you back.", "Hang on, nearly done.", "Relax, I've done this before.", "Just a sec, Chief.", "Don't move, I'm welding.", "There we go..." },
        [FFC_S_GOT_REVIVED] = { "There he is! Welcome back.", "Back on your feet, boss!", "Good to see you up!", "Told you I'd get you.", "Don't scare us like that!", "Round two, Chief.", "Alive and kicking.", "Back in business." },
        [FFC_S_BOT_DOWN] = { "I'm hit! Chief, a little help?", "Ow. Okay. Ow. Down.", "Man down... that's me!", "I'd like a revive, please.", "Not great, not great.", "Little help over here!", "Down, down, I'm down!", "Anyone got a patch kit?" },
        [FFC_S_BOT_REVIVED] = { "Thanks, boss! Owe you one.", "Back up! You're a lifesaver.", "That's what friends are for.", "I'll buy you a drink.", "Thanks! Good as new.", "Rejoining the dance.", "Ahh, much better.", "You're the best, Chief." },
        [FFC_S_FRIENDLY_FIRE] = { "Hey! Friendly here!", "Watch it, boss!", "Ow! Not the target!", "Easy, Chief, it's me!", "That's my armour you're hitting.", "Aim a little left.", "Rude! But okay.", "Whoa, careful!" },
        [FFC_S_PICKUP] = { "Ooh, new toy!", "Nice find, Chief.", "That's a good one.", "Upgrade time!", "Look at that beauty.", "Bring that to the party.", "Now we're talking.", "Heavy hitter, boss." },
        [FFC_S_AMMO_OUT] = { "Chief, you're dry!", "Click! Reload, boss!", "Out of ammo? Swap!", "Empty! Find some more!", "Time to switch, Chief.", "Ammo, ammo, ammo!", "Out? Use your pistol!", "Reload! I'll cover." },
        [FFC_S_IDLE] = { "Chief? You still there?", "Taking a nap, boss?", "Anybody home?", "I'm bored. Are you bored?", "Is it break time?", "Hello? Earth to Chief.", "Don't leave me hanging.", "Well, this is peaceful." },
        [FFC_S_GAME_OVER] = { "No... Chief... no.", "That's... that's not good.", "We lost him.", "Aw, boss...", "Rest easy, Chief.", "I'm sorry we couldn't...", "Somebody kill the lights.", "Damn it all." },
        [FFC_S_VICTORY] = { "We did it! Wave ten, baby!", "Ha! Take that, trouble!", "That's what I'm talking about!", "Drinks are on me, Chief.", "Victory, boss!", "Best shift ever.", "Anchors aweigh!", "I knew we'd win." },
        [FFC_S_V_OFFER] = { "I'll drive! Climb in, Chief!", "Keys? Don't need 'em. I drive.", "Let me drive, boss, please!", "Tug pilot's fiancee. I drive.", "Wheel's mine, Chief!", "Hop in, I'll get us there." },
        [FFC_S_V_GET_IN] = { "Get in, Chief, quick!", "Taxi's here, boss!", "Hop in! Lots of room!", "Last call, climb in!", "In, in, in!", "Door's open, Chief." },
        [FFC_S_V_HOLD_ON] = { "Hold on to something!", "Hold on, boss!", "Bumpy ride ahead!", "Brace yourself!", "Here we go, hang on!", "Hold tight, it's gonna bounce!" },
        [FFC_S_V_REFUSE] = { "Fine, you drive. I'll shoot.", "Not my turn? Okay, gunner!", "I'll take the gun, Chief.", "Seat's taken. Gun it is!", "I'll ride shotgun, sure!", "Rather shoot than steer? Fine." },
        [FFC_S_V_NICE_SHOT] = { "Nice shot from the seat!", "That's some shooting, Chief!", "Beautiful, from a moving car!", "You shoot, I steer. Perfect!", "Ha! Drive-by!", "Smooth drive, smooth shot!" },
        [FFC_S_V_CRASH] = { "Whoa! Sorry sorry!", "That tree jumped out at me!", "Okay, that's on the road.", "Everyone alive? Great!", "Bumper's a goner. Oops.", "Forgot about that rock." },
        [FFC_S_V_ABANDON] = { "Bailing out! Bail out!", "Out! Everybody out!", "She's done, get off!", "Abandon ship, Chief!", "Jumping! Don't follow the car.", "Thanks for the ride, old girl." },
        [FFC_S_R_FOLLOW_TIGHT] = { "On you, Chief.", "Right behind you, boss.", "Sticking close!", "Like glue, Chief.", "Sure thing, I'm here.", "Tight as a rivet." },
        [FFC_S_R_COVER] = { "Got your back, Chief!", "Covering you, boss.", "Nobody touches you.", "I'm your shadow.", "Watching your six.", "Cover's on, go!" },
        [FFC_S_R_AWAY] = { "Giving you room, boss.", "Backing off. Shout if you need me.", "Okay okay, space it is.", "I'll haunt the edges.", "Not offended. Much.", "Far side, got it." },
        [FFC_S_R_HELP] = { "Coming, Chief!", "On my way, boss!", "Hang on, I'm right there!", "Patch kit's out, hold on!", "Reviving first. Everything else waits.", "Medic's coming!" },
        [FFC_S_R_ATTACK] = { "Charging in!", "Let's go get 'em!", "Push! Push!", "Here we go, boss!", "Full steam ahead!", "Hit them hard!" },
        [FFC_S_R_HOLD] = { "Holding here, Chief.", "Dropping anchor.", "Anchored. Not moving.", "Not moving, boss.", "Rooted. Like a tree.", "Holding the line." },
        [FFC_S_R_FOLLOW] = { "Following, boss.", "Lead the way, Chief!", "Right behind you.", "Moving up!", "Lead on, skipper.", "On your tail." },
        [FFC_S_R_AMMO] = { "Plenty left, Chief.", "Half a magazine. Enough.", "I've got spare. Want some?", "Counting rounds, don't worry.", "Low, but I'll manage.", "Full tank, boss." },
        [FFC_S_R_WEAPON] = { "Assault rifle. Old reliable.", "Whatever's loudest.", "Rifle and a smile.", "The usual. Rifle.", "Something with a big bang.", "Ask my rifle, it's chatty." },
        [FFC_S_R_THANKS] = { "Anytime, Chief!", "Think nothing of it.", "That's what I'm here for.", "You'd do the same!", "My pleasure, boss.", "Easy as pie." },
        [FFC_S_R_SORRY] = { "Ha, no worries, Chief.", "Water under the hull.", "Don't sweat it.", "Happens to the best.", "Forgiven. Mostly.", "I'll live!" },
        [FFC_S_R_NICE] = { "Aw, thanks, Chief!", "Team effort, boss.", "We make a good crew.", "Ha! Flattery works.", "Right back at you.", "All you, Chief." },
        [FFC_S_R_WTF] = { "I know, right?", "Same, boss. Same.", "Weird day, huh.", "Don't look at me!", "It's fine! It's fine!", "We'll sort it out." },
        [FFC_S_R_LOL] = { "Ha ha!", "Good one, Chief.", "I'm here all week.", "Ahaha, yes!", "Laughing on the inside.", "That's the spirit." },
        [FFC_S_R_HI] = { "Hey, Chief!", "Hello, boss!", "Hi! Ready when you are.", "Yo! Reef here.", "Morning, skipper.", "Well hello!" },
        [FFC_S_R_WHO] = { "Reef. Hull rigger by trade.", "Tamsin Ouko, call me Reef.", "Reef. Yard rat. Sergeant now.", "Reef! I fix and shoot things.", "Name's Reef. Fun is my job.", "Reef, Blue team. Pleased!" },
        [FFC_S_R_UNKNOWN] = { "Uh, say again, Chief?", "Didn't catch that, boss.", "Sorry, lost me there.", "Pardon?", "Can you rephrase that?", "Huh? Anyway!" },
        [FFC_S_R_DRIVE] = { "Driver's seat, yes!", "I'll take the wheel!", "Finally! Hop on!", "Driving, Chief!", "Buckle up, boss.", "My favourite job!" },
        [FFC_S_R_GET_IN] = { "Coming to get you, boss!", "Wait there, I'm on my way!", "Taxi's coming, Chief!", "Hold still, picking you up!", "Be right there!", "Pickup in progress!" },
        [FFC_S_R_GUNNER] = { "Gunner? I'm on the gun!", "Taking the turret, Chief.", "On the gun, boss!", "Guns! Love guns.", "Gunning it. Literally.", "Riding the big gun!" },
        [FFC_S_R_STOP] = { "Stopping the car.", "Braking, Chief!", "Parked!", "Engine off, boss.", "Whoa there, stopping!", "Standing still." },
        [FFC_S_R_GET_OUT] = { "Out of the wagon!", "Bailing out, boss.", "Getting out!", "Hopping off!", "On foot again.", "Door's open, out I go." },
    },
    [1] = {   /* KILN: terse, dry, counts rounds, chews mints */
        [FFC_S_KILL] = { "Down.", "One.", "Clean.", "Good round.", "Acceptable.", "Chief's still got it.", "Next.", "That's how it's done." },
        [FFC_S_HEADSHOT] = { "Head. Good.", "Dead on.", "That's a headshot, Chief.", "Textbook.", "Dropped him like a sack.", "Fine shooting.", "One round. Respect.", "I'd have missed that." },
        [FFC_S_MULTIKILL] = { "Multiple down. Nice.", "That's a pile.", "Back to back. Good.", "Efficient.", "That's the way.", "Count 'em later.", "Three, four. Whatever. Good.", "Chief's busy." },
        [FFC_S_BIG_ENEMY] = { "Heavy contact.", "Big one. Spread out.", "Hunter. Flank it.", "Focus fire.", "Don't get close to that.", "Eyes up, big target.", "I'll draw it. You shoot.", "Armour. Aim for the seams." },
        [FFC_S_CARRIER] = { "Carrier. Range. Now.", "Don't let it reach us.", "Shoot it far away.", "Infection forms in that one.", "Back off, pop it.", "Carrier. Keep your distance.", "Burst it at distance.", "Chief, put one in it." },
        [FFC_S_WAVE_START] = { "Contact. Form up.", "New wave. Eyes open.", "Here we go.", "Weapons ready.", "Stay tight.", "Another wave. Standard.", "Check your ammo.", "Sound off if hit." },
        [FFC_S_WAVE_CLEAR] = { "Clear.", "Wave down. Good.", "Reload. Take stock.", "That's one. Next one's worse.", "Check your gear.", "Well done.", "Take a breath.", "Stay sharp. Not done." },
        [FFC_S_WAVE_10] = { "Last wave. Everything's coming.", "All in. Hold the line.", "This is it. Stay alive.", "Don't waste ammo.", "Wave ten. Dig in.", "Whatever happens, good shooting.", "Stay together.", "Chief. With you to the end." },
        [FFC_S_PLAYER_LOW] = { "Chief, health critical.", "Pull back. Now.", "You're hurt. Get cover.", "Fall back. I'll cover.", "Find a health pack.", "Don't be stubborn.", "Your shield's gone.", "Move, Chief!" },
        [FFC_S_PLAYER_DOWN] = { "Man down! Moving!", "Chief's down. Cover!", "I'm coming. Keep him alive.", "Get him up! Now!", "Cover fire! Chief's down!", "Hold on, Chief.", "Down! Revive, revive!", "Not on my watch." },
        [FFC_S_REVIVING] = { "Hold still.", "Reviving. Quiet.", "Working. Wait.", "Almost there, Chief.", "Stay down a second.", "Patching. Hold on.", "Easy. I've got you.", "Few seconds." },
        [FFC_S_GOT_REVIVED] = { "Up. Good.", "Welcome back, Chief.", "Don't do that again.", "On your feet. Move.", "Glad you're up.", "Back in the fight.", "That's one life spent.", "Good. Let's go." },
        [FFC_S_BOT_DOWN] = { "Hit. I'm down.", "Down. Need a hand.", "Argh. Cover me.", "Man down. Me. Again.", "Revive me. Please.", "Down. Keep shooting.", "Hurts. Come get me.", "Medic." },
        [FFC_S_BOT_REVIVED] = { "Thanks.", "Back up. Good looking out.", "I owe you.", "Appreciate it.", "Up. Moving.", "Got it. Thanks, Chief.", "Back in. Won't forget.", "Good. Let's go." },
        [FFC_S_FRIENDLY_FIRE] = { "Watch your fire.", "Friendly. I'm friendly.", "Check your target, Chief.", "That's me.", "Hey. Eyes.", "Don't do that.", "Cease fire on me.", "Careful." },
        [FFC_S_PICKUP] = { "Good weapon.", "Nice pickup.", "Use it well.", "That'll do.", "Solid choice.", "Keep it loaded.", "Smart.", "Don't waste it." },
        [FFC_S_AMMO_OUT] = { "Dry. Reload.", "Empty. Swap weapons.", "Chief, you're out.", "Cover him! He's dry!", "Switch. Now.", "Check your mag.", "No ammo. Move.", "Reload. I'll watch." },
        [FFC_S_IDLE] = { "Chief. Move.", "Waiting.", "Still with us?", "Time's wasting.", "Something wrong?", "We're sitting ducks.", "Standing still gets you dead.", "Let's go." },
        [FFC_S_GAME_OVER] = { "Chief's down. For good.", "Damn.", "We failed him.", "It's over.", "I'm sorry, Chief.", "Hell.", "Should've been me.", "Rest." },
        [FFC_S_VICTORY] = { "Done. Good work.", "We held. Well done.", "That was a fight.", "Proud of you all.", "Victory. Stay sharp.", "Good soldiers.", "Respect, Chief.", "Not bad at all." },
        [FFC_S_V_OFFER] = { "I'll drive.", "Nobody else? I'll drive.", "Get in. I'll take it.", "Fine. Driving.", "Somebody has to. Me.", "Take the gun. I drive." },
        [FFC_S_V_GET_IN] = { "Get in.", "In. Now.", "Move, Chief. Get in.", "Hop on.", "Don't make me wait.", "Mount up." },
        [FFC_S_V_HOLD_ON] = { "Hold on.", "Brace.", "Hold tight.", "Rough road. Hold.", "Stay low. Hold on.", "Here we go. Hold." },
        [FFC_S_V_REFUSE] = { "Not driving. I'll gun.", "You drive. I shoot.", "Take the wheel. Gun's mine.", "Not my favourite. Gun.", "Someone else drives.", "Fine. Gunner." },
        [FFC_S_V_NICE_SHOT] = { "Good shot, moving.", "Nice shooting.", "Hit while moving. Good.", "Clean hit.", "That's how you do it.", "Respect." },
        [FFC_S_V_CRASH] = { "Hell. Rock.", "That's my fault.", "Everyone alive?", "Bumper's gone. Whatever.", "Fix it later.", "Hit something. Moving on." },
        [FFC_S_V_ABANDON] = { "Out. Out now.", "Bail out.", "She's dead. Move.", "Out, Chief!", "Abandon vehicle.", "Dismount." },
        [FFC_S_R_FOLLOW_TIGHT] = { "On you.", "Close. Understood.", "Right here, Chief.", "Moving in.", "Tight. Copy.", "Staying close." },
        [FFC_S_R_COVER] = { "Covering.", "Got your six.", "Nothing gets through.", "Watching. Go.", "Copy. Covering.", "Your back's mine." },
        [FFC_S_R_AWAY] = { "Copy. Falling back.", "Space. Fine.", "Backing off.", "Moving out.", "Far side. Understood.", "Okay. Out of your way." },
        [FFC_S_R_HELP] = { "Moving. Hold on.", "Coming, Chief.", "On it.", "Revive first. Copy.", "Hang on, almost there.", "Hold tight." },
        [FFC_S_R_ATTACK] = { "Pushing.", "Going in.", "Copy. Aggressive.", "Let's break them.", "Hitting them now.", "Moving up. Fire." },
        [FFC_S_R_HOLD] = { "Holding.", "Staying put.", "Position held.", "Not moving.", "Copy. Hold.", "Static." },
        [FFC_S_R_FOLLOW] = { "Following.", "Lead on.", "Behind you.", "Copy.", "On your six.", "Moving." },
        [FFC_S_R_AMMO] = { "Counted. Enough.", "Two mags. Fine.", "Spare. Want it?", "Low. Careful.", "Fine. Always counting.", "Full. Don't worry." },
        [FFC_S_R_WEAPON] = { "Rifle. What else.", "Whatever works.", "Rifle. Always rifle.", "The big one.", "Standard issue.", "Does it matter? It shoots." },
        [FFC_S_R_THANKS] = { "Anytime.", "Sure.", "Don't mention it.", "That's the job.", "Mm.", "You'd do the same." },
        [FFC_S_R_SORRY] = { "Forget it.", "It's fine.", "Happens.", "Noted. Moving on.", "Don't do it twice.", "Mm. Accepted." },
        [FFC_S_R_NICE] = { "Mm. Thanks.", "Team did it.", "Good. Keep going.", "Don't get cocky.", "Appreciated.", "Back at you." },
        [FFC_S_R_WTF] = { "Mm.", "Agreed.", "Focus.", "Breathe. Aim.", "It is what it is.", "Deal with it." },
        [FFC_S_R_LOL] = { "Heh.", "Funny. Now shoot.", "Mm.", "Heh. Okay.", "I laughed. Inside.", "Cute." },
        [FFC_S_R_HI] = { "Chief.", "Hey.", "Here.", "Morning.", "Ready.", "Sir." },
        [FFC_S_R_WHO] = { "Kiln. Master Sergeant.", "Dov Reznik. Call me Kiln.", "Kiln. Ex Marine. Old.", "Kiln. Red team.", "Kiln. Ask Quill, he talks more.", "Kiln. I shoot. That's it." },
        [FFC_S_R_UNKNOWN] = { "Didn't copy.", "Say again.", "Repeat?", "Clearer, Chief.", "No idea. Go on.", "Mm?" },
        [FFC_S_R_DRIVE] = { "Driving.", "Fine. I'll drive.", "Wheel's mine.", "Okay. Driving.", "Copy. Driving.", "Get in." },
        [FFC_S_R_GET_IN] = { "Coming.", "On my way.", "Stay put. Pickup.", "Wait there.", "Pickup, copy.", "Be there." },
        [FFC_S_R_GUNNER] = { "On the gun.", "Gunner. Copy.", "Gun's mine.", "Taking the turret.", "Copy. Gunning.", "Gun. Fine." },
        [FFC_S_R_STOP] = { "Stopping.", "Halted.", "Parked.", "Engine off.", "Copy. Stop.", "Holding here." },
        [FFC_S_R_GET_OUT] = { "Out.", "Dismounting.", "Copy. Out.", "Off the vehicle.", "Foot mobile.", "Getting out." },
    },
    [2] = {   /* QUILL: earnest, nervous, polite, numbers, "uh" and "sorry" */
        [FFC_S_KILL] = { "Uh, nice shot, Chief!", "That's, like, twelve in a row?", "Got him! Uh, sorry. Good.", "Wow. Okay. Wow.", "Target down. Probably.", "I counted that one!", "Nice! Uh, sir.", "You make it look easy." },
        [FFC_S_HEADSHOT] = { "Headshot! Uh, the good kind.", "Right in the visor!", "Ninety percent? I'd say ninety.", "Whoa. How?", "Teach me that someday.", "Pilar's gonna love this story.", "Perfect! Sorry, perfect!", "Better than textbook." },
        [FFC_S_MULTIKILL] = { "Oh my gosh, three!", "Okay that's a lot of kills.", "Chain! That's a chain!", "Stats are going crazy.", "I'm writing this down.", "Uh. Is that a record?", "Wow wow wow.", "Never be your enemy." },
        [FFC_S_BIG_ENEMY] = { "That's... that's really big.", "Uh, Chief? Big one!", "Estimated two tonnes. Maybe three.", "Please don't be a Hunter.", "Heavy! Heavy contact!", "Can we, uh, go around it?", "It sees us. It sees us!", "Okay. Okay. We can do this." },
        [FFC_S_CARRIER] = { "Carrier! It's a carrier!", "Don't let it near me please.", "It'll burst! It'll burst!", "Ew ew ew carrier.", "Okay shooting the big sack.", "Chief, shoot it, shoot it!", "Back up, I'm not ready.", "Why are they always squishy?" },
        [FFC_S_WAVE_START] = { "Uh, here we go again!", "New wave! I'm ready. Mostly.", "Okay. Breathe. Breathe.", "Wave incoming!", "Stay together, okay?", "More than last time, I think.", "Chief, I've got your flank!", "Oh no. Oh yes. Okay." },
        [FFC_S_WAVE_CLEAR] = { "We did it! Uh, wave clear!", "I'm still alive! Great!", "That went... okay?", "Everyone good? Anyone?", "Nice work, team!", "Whew. Okay. Whew.", "Quick! Reload!", "Pilar's gonna hear about this." },
        [FFC_S_WAVE_10] = { "Wave ten?! That's so many!", "Oh no. Oh no no no.", "Okay! Final wave! Okay!", "I'm not scared! A little scared.", "Please let me live.", "Chief, I'm right behind you!", "Don't leave me!", "This is nuts!" },
        [FFC_S_PLAYER_LOW] = { "Chief you're hurt! You're hurt!", "Health! Health's low!", "Please get behind something!", "I can't lose you, sir!", "Medkit! There's one somewhere!", "Retreat! Retreat!", "Uh, hang on, hang on!", "I'm coming! I'm coming!" },
        [FFC_S_PLAYER_DOWN] = { "Chief?! CHIEF?!", "Oh no oh no oh no!", "I'm coming! Sorry! Coming!", "Please be okay please!", "Stay with me, sir!", "I can do this. Reviving!", "Don't die don't die!", "Somebody help! I mean me!" },
        [FFC_S_REVIVING] = { "Okay okay okay hold still.", "Reviving! Reviving!", "Almost! Uh, almost!", "I read about this!", "Stay with me, sir!", "Don't move! Please don't!", "Just... one... second...", "I've got you, I've got you!" },
        [FFC_S_GOT_REVIVED] = { "You're up! You're up!", "Oh thank goodness!", "Sir! You're alive!", "I did it! I revived you!", "Whew! That was close!", "Don't do that again. Please.", "I'm so glad. Wow.", "Okay! Back to work!" },
        [FFC_S_BOT_DOWN] = { "I'm hit! I'm hit! Ow!", "Help! I'm down!", "Oh no, it hurts, it hurts!", "Somebody? Anybody?", "Chief! Please!", "Tell Pilar I... Ow.", "I'm down! Sorry!", "Uh, little help here?" },
        [FFC_S_BOT_REVIVED] = { "Thank you! Thank you!", "You saved me! Seriously!", "I'm okay! I'm okay!", "Wow! Thanks, sir!", "I owe you big time.", "Okay! Back to fighting!", "I won't mess up again.", "You're amazing, truly." },
        [FFC_S_FRIENDLY_FIRE] = { "Ow! It's me! It's Quill!", "Friendly! I'm friendly!", "Uh, Chief? That hurt!", "Please don't shoot me!", "Sorry! Sorry! I mean ow!", "I'm on your side, sir!", "Eep! Watch it!", "Okay that wasn't nice." },
        [FFC_S_PICKUP] = { "Ooh! What's that one do?", "Nice weapon!", "Is that... the good gun?", "That looks powerful!", "Can I see it after?", "Whoa! Shiny!", "Careful with the recoil!", "Awesome!" },
        [FFC_S_AMMO_OUT] = { "Chief, you're out of ammo!", "Click! You're empty!", "Reload! Reload!", "Uh, sir? You're dry!", "Try the other weapon!", "There's ammo somewhere!", "I could toss you a mag. Maybe.", "Empty! Empty!" },
        [FFC_S_IDLE] = { "Uh, Chief? Are you okay?", "Did I do something wrong?", "I'm still here! Hello?", "Should I do something?", "Is this a test?", "It's quiet. I don't like it.", "I can hear my heartbeat.", "Uh... hi? Anyone?" },
        [FFC_S_GAME_OVER] = { "No! No no no!", "Chief?! Please!", "I'm so sorry!", "It can't be over.", "This isn't happening!", "I should have helped.", "Pilar... I'm sorry.", "Chief!" },
        [FFC_S_VICTORY] = { "We won! We WON!", "I can't believe it!", "I'm gonna tell everybody!", "Wow! We actually did it!", "Pilar's gonna freak!", "Chief, you're incredible!", "Yes! Yes yes yes!", "I survived! I survived!" },
        [FFC_S_V_OFFER] = { "Uh, I'll... no, you drive!", "Can someone else drive? Please?", "I'll... gun! I'll gun.", "I can drive! Uh... no.", "I'm better on the gun, sir.", "Driving? Me? Uh, no." },
        [FFC_S_V_GET_IN] = { "Chief! Get in! Please!", "In, in! Come on!", "Hop in, sir!", "Quick, get in!", "I saved you a seat!", "Uh, there's room!" },
        [FFC_S_V_HOLD_ON] = { "Hold on! Hold on!", "Hang on, sir!", "Oh no, it's bumpy!", "Everybody hold on!", "Hold, hold, hold!", "I'm holding! Are you holding?" },
        [FFC_S_V_REFUSE] = { "No way I'm driving!", "Not me! I'll gun!", "I'm a terrible driver!", "Please don't make me drive.", "I crashed once. Never again.", "Gunner! I'm a gunner!" },
        [FFC_S_V_NICE_SHOT] = { "Nice shot, sir!", "Wow! From a moving car!", "That was amazing!", "You hit it! Moving!", "Perfect aim, bumpy ride!", "I'm so impressed!" },
        [FFC_S_V_CRASH] = { "AAAH! Crash!", "We hit something!", "Sorry! Not me! I mean sorry!", "Is everyone okay?!", "That was a big rock.", "Ow. Ow. Ow." },
        [FFC_S_V_ABANDON] = { "Out! Out out out!", "It's on fire!? Get out!", "Everybody off!", "Bail! Bail!", "Abandon! Abandon!", "Jumping! Sorry!" },
        [FFC_S_R_FOLLOW_TIGHT] = { "Right next to you, sir!", "Close! Staying close!", "Uh, yes! On you!", "Okay! Not leaving you!", "I'm here! Right here!", "Close as I can!" },
        [FFC_S_R_COVER] = { "I've got your back!", "Covering you! Uh, sir!", "Okay, watching your six!", "Nobody gets past me. Hopefully.", "On it! On it!", "I'll try my best!" },
        [FFC_S_R_AWAY] = { "Oh. Okay. Sorry.", "Giving you space, sir!", "Was I too close? Sorry!", "Okay! Backing up!", "Uh, understood!", "Staying out of your way!" },
        [FFC_S_R_HELP] = { "Coming! Coming!", "I'm on it, sir!", "Hold on, I'm here!", "Reviving first! Okay!", "I've got you!", "Hang in there!" },
        [FFC_S_R_ATTACK] = { "Okay! Attacking!", "Uh, charge? Charge!", "Going in! I think!", "Here goes nothing!", "For Pilar! Go!", "Pushing up!" },
        [FFC_S_R_HOLD] = { "Holding! Not moving!", "Okay, staying right here.", "Position held, sir!", "I'll wait!", "Standing still. Got it.", "Not budging!" },
        [FFC_S_R_FOLLOW] = { "Following, sir!", "Right behind you!", "Lead the way!", "Okay! On your tail!", "Uh, coming!", "Following! Following!" },
        [FFC_S_R_AMMO] = { "Seventy percent. Roughly.", "I've got two spare mags!", "Low! Uh, lowish!", "Plenty, I counted!", "Not much. Sorry.", "Full! I checked twice!" },
        [FFC_S_R_WEAPON] = { "Assault rifle! The standard one.", "A rifle. It's, uh, loud.", "Rifle. I qualified on it!", "Rifle, sir. Always rifle.", "The one with the trigger.", "I think it's called rifle." },
        [FFC_S_R_THANKS] = { "Oh! You're welcome!", "Anytime, sir!", "No problem!", "Happy to help!", "Aw, thanks for saying!", "Of course!" },
        [FFC_S_R_SORRY] = { "No no, it's okay!", "It's fine! Really!", "Don't worry, sir!", "I'm okay! Only a little hurt.", "Accidents happen!", "Forgiven! Totally!" },
        [FFC_S_R_NICE] = { "Oh! Thank you, sir!", "Really? Wow. Thanks!", "You're nicer than the manual!", "Aw! You too!", "That means a lot!", "Thanks! I'm blushing." },
        [FFC_S_R_WTF] = { "I know! Me too!", "Right?! Uh, right.", "It's a lot, sir.", "Breathe. We breathe.", "Don't panic. Sorry, I'm panicking.", "I have no idea either!" },
        [FFC_S_R_LOL] = { "Ha ha! Good one!", "Hehe! Uh, yes!", "That's funny, sir!", "Hahaha! Sorry! Funny!", "I snorted. Sorry.", "Ha! Okay!" },
        [FFC_S_R_HI] = { "Hi, sir!", "Hello! Hi!", "Uh, hello, Chief!", "Hey! Quill here!", "Hi! Hi. Hello.", "Greetings, sir!" },
        [FFC_S_R_WHO] = { "Quill! Sorrel Aldana! Uh, Quill.", "Quill, White team. Hi!", "Sorrel. They call me Quill.", "Quill! Ex logistics. Sorry.", "I'm Quill! New guy. Still.", "Quill! Chief's biggest fan." },
        [FFC_S_R_UNKNOWN] = { "Uh, sorry, say that again?", "I didn't catch that, sir!", "Sorry? What was that?", "Um... I don't know that one.", "Could you, uh, simplify?", "Sorry! I'm lost." },
        [FFC_S_R_DRIVE] = { "Drive?! I mean, okay...", "Uh, I'll try! Sorry!", "No way! Okay, maybe.", "Please let me gun.", "I'll try not to crash!", "Okay. Deep breath. Driving." },
        [FFC_S_R_GET_IN] = { "Coming to get you!", "Hold on, I'll find you!", "Pickup! On my way!", "Wait there, sir!", "Okay! Picking you up!", "I'll be right there!" },
        [FFC_S_R_GUNNER] = { "Gunner! Yes! On the gun!", "I love the gun!", "Okay! Taking the turret!", "On it! Pew pew.", "Gun! Great!", "Aim, fire. I can do that." },
        [FFC_S_R_STOP] = { "Stopping! Uh, stopped!", "Brakes! Brakes!", "Parked, sir!", "Okay! Engine off!", "Whoa. Stopping!", "Standing still. Great." },
        [FFC_S_R_GET_OUT] = { "Out! Getting out!", "Okay! Off I go!", "Out of the car!", "Hopping out, sir!", "Phew. Solid ground.", "On foot!" },
    },
};

#endif
