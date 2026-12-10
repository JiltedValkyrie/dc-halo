# Bot mood lines (Scholar, 2026-11-03; hardware note 19, P2). DATA ONLY. Shown behind the kill feed; typed player chat (note 18) is a DEPARTURE not built (OpenCE voice only).

No canon source: CE, H2, H3 have no canned text chat. Lines are mine, Halo voice (UNSC callsign / Elite rank flavour from MP_BOT_NAMES.md), ASCII, max 28 chars so one HUD row at 8 px font fits 640 wide with the name. Lead can cut rows; keep at least 2 per mood per voice so repeats feel rare. Budget line at the end.

Moods (hers): trash_talk, friendly_fire (bot was shot by a mate), happy (kill), stoked (streak 3+ / power weapon), annoyed (died), angry (died 3 in a row), rage_quitting (down 10+ kills), rude (killed by a mate / teabag). Voices: Q = theQuietType (Ranger), L = theLoudOne (Bravo), N = theNaturalLeader (Ultra), S = takesTooSeriously (Zealot), U = takesTooUnseriously (Kilo), J = theJokester (Tango), F = theFlirtyGirlSpartan (Echo). Shared pool (A) any voice, used when a voice has no row for the mood.

| voice | mood | line |
|---|---|---|
| Q | trash_talk | ... |
| Q | trash_talk | Seen you. |
| Q | friendly_fire | Check fire. |
| Q | friendly_fire | That was me. |
| Q | happy | Down. |
| Q | stoked | Still here. |
| Q | annoyed | Hm. |
| Q | angry | Enough. |
| Q | rage_quitting | Done talking. |
| Q | rude | Nice. Real nice. |
| L | trash_talk | COME GET SOME! |
| L | trash_talk | WHO WANTS IT?! |
| L | friendly_fire | HEY! SAME TEAM! |
| L | friendly_fire | OW! WATCH IT! |
| L | happy | HAHA! YES! |
| L | happy | BOOM! |
| L | stoked | CAN'T STOP ME! |
| L | annoyed | WHAT?! NO WAY! |
| L | angry | THAT'S IT! |
| L | rage_quitting | I'M OUT. UNPLUG ME. |
| L | rude | REAL FUNNY. |
| N | trash_talk | Hold the line. They'll come. |
| N | friendly_fire | Watch your fire, Spartan. |
| N | friendly_fire | Friendlies ahead. |
| N | happy | Target down. Keep moving. |
| N | happy | Clean. |
| N | stoked | Push them. Now. |
| N | annoyed | Regroup on me. |
| N | angry | Stop dying. All of you. |
| N | rage_quitting | We're done here. |
| N | rude | Noted. |
| S | trash_talk | You fight without honour. |
| S | trash_talk | Face me. |
| S | friendly_fire | Mind your weapon, fool. |
| S | happy | Your death was clean. |
| S | happy | As it should be. |
| S | stoked | None can stand before me. |
| S | annoyed | A lucky shot. |
| S | angry | I will not fall again. |
| S | rage_quitting | This is beneath me. |
| S | rude | Cowards. All of you. |
| U | trash_talk | hi :) |
| U | trash_talk | wait which way is base |
| U | friendly_fire | lol was that you |
| U | friendly_fire | oops wrong button |
| U | happy | oh! i got one! |
| U | happy | that counts right |
| U | stoked | ok ok ok i'm good now |
| U | annoyed | welp |
| U | angry | rude |
| U | rage_quitting | going for a snack |
| U | rude | wow. ok. |
| J | trash_talk | Free rockets, this way! |
| J | trash_talk | Knock knock. |
| J | friendly_fire | Plot twist. |
| J | friendly_fire | Team killer, nice tag. |
| J | happy | Stuck the landing. |
| J | happy | Delivered. |
| J | stoked | I'm on a roll. Literally. |
| J | annoyed | Rude, but fair. |
| J | angry | Ok, now I'm trying. |
| J | rage_quitting | Taking my ball home. |
| J | rude | Classy. |
| F | trash_talk | Come closer, Spartan. |
| F | trash_talk | Miss me? |
| F | friendly_fire | Careful, that's my good side. |
| F | friendly_fire | Hey! Rude! |
| F | happy | Needler's a lady's gun. |
| F | happy | Sorry, handsome. |
| F | stoked | Can't catch me. |
| F | annoyed | Hmph. Lucky. |
| F | angry | Fine. No more nice. |
| F | rage_quitting | I'm bored of this. |
| F | rude | Tasteless. |
| A | trash_talk | Try the pistol. |
| A | friendly_fire | Same team! |
| A | happy | Got one. |
| A | stoked | On a spree. |
| A | annoyed | Spawn camper. |
| A | angry | Again?! |
| A | rage_quitting | gg. Out. |
| A | rude | Really? |

## Budget

| what | number |
|---|---|
| lines | 82 (7 voices x 8 moods, 1-2 each, + 8 shared) |
| longest line | 29 chars ("Careful, that's my good side.") |
| text bytes (NUL per line, counted) | 1,265 B |
| as 8 x 8 table of u16 offsets + u8 counts | + 192 B |
| total resident (if all in RAM) | about 1.5 KB |

Cheaper: keep only voice rows for the bots on this map (3-4 bots in Team Slayer small maps) and load the pool from disc per match: 7 bots x 8 moods x 2 lines = 112 lines max, same 1.7 KB ceiling. Cadence rule for MP session: one line per bot per 20 s max, one on screen at a time, 3 s hold, so the feed never floods (OpenCE kill feed is 4 rows).
