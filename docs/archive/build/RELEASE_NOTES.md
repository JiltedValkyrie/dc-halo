# Halo: Dreamcast Evolved -- release notes

## v0.60 b3 -- MP 0.30

Campaign:
- Banshee engine and contrail sound on Banshee flights in The Maw, in the Keyes ending cutscene, and in the insertion and extraction of The Maw.
- Cortana's chest gives off a soft violet breathing light that lights nearby surfaces. On all quality presets.
- Enemies hear gunshots: nearby enemies notice a shooter by sound, not only sight.
- Enemies dive out of grenades and vehicles. Marines walk off live grenade zones.
- Cutscenes: screen shake moves sprites, effects and the HUD with the view. Banshees get wingtip trails. Animations blend smoothly between clips. Held weapons no longer fire constantly.

Graphics:
- Metal walls, floors and ceilings in Forerunner-style rooms carry relief lit from the upper left, on every map.
- Textures with no transparency use the cleaner 565 colour format.

Settings:
- The live bump-map option is gone from VIDEO > DISTANCE. DISTANCE has 5 rows.
- AGE slider remapped: the new default feels like the old 25. Soft body parts follow the chest at the right ratio.

## v0.60 b2 -- MP 0.30

Campaign:
- The Pillar of Autumn: grunts and elites panic, grunts throw grenades.
- The Pillar of Autumn cutscenes: faces on Keyes and Cortana, speaker mouths, screen filters and sound levels. The cryo and final-words music carries on into the level.
- Cutscene music plays in the scenes: The Maw, The Silent Cartographer, Assault on the Control Room, 343 Guilty Spark, Keyes.
- Keyes: the captain and fall music carries into the level.
- Hunters: the charge glow shows from far away.
- Fuel rod shots: bigger ball with a trail.
- Banshee: wingtip ribbon.
- Spec Ops Elites with plasma rifles no longer fire every tick; every weapon holds its own rate.

Multiplayer:
- Bots swap and pick up weapons.
- Bot personalities: walker, teabagger, jumper, coward, zerger, clown.

Map editor:
- Recommended Settings button: adds a fresh all-enabled version with every enemy and ally spawn on.
- Pins placed in the editor are baked into the maps.

VMU:
- VMU 2 Cortana redrawn as a solid pixel chibi. She knocks, waves, spins with a bounce, and walks up to the glass to wink at you.
## v0.55 b13 -- MP 0.45

Multiplayer goes online. Up to 8 players in a public list or by typed address, on Flycast, in a browser, or on a real Dreamcast over a modem through DreamPi. Warthogs and bots online. A real console joined a listed match over a modem, through the relay, and played it (session on the same code before the final version stamp).

Online play:
- FIND MATCH: a public list of open games. Host one, or pick one and join. No port forwarding, and no addresses shown.
- HEAD-TO-HEAD: typed address. LOCAL (LAN): the host page shows its LAN address.
- Up to 8 players, 4 humans at most. Bots run on the host. 3 or more humans: Flycast only.
- Slayer and Team Slayer. Kills, deaths, respawns, pickups and scores stay in step.
- Warthogs on Blood Gulch: walk up, take a seat, D-PAD LEFT to exit. A guest can drive and run players over. Played on a real Dreamcast.
- Other players' muzzle flash, tracers, swings, grenades and shot sounds. Guest's own shots play their sound, confirmed on a real Dreamcast.
- Guest at a Warthog gun: the turret follows your aim and a passenger's shots count. See known issues.
- Horn and gun heat online.

Players:
- Your name and CUSTOMISE colour show on every console in free for all.
- If two players pick the same colour, the later joiner shows the next free colour for that match. Your saved colour doesn't change. Team and bot colours don't change.
- Two players with the same name: the later joiner reads `SPC-2`.
- The other player sees your female Spartan and hears her death cry. Flycast only.

Real Dreamcast:
- SET UP ONLINE PLAY: a real console and VMU can register for FIND MATCH. Saves to the VMU, keep moving the stick and triggers until 100%. A dead clock battery is fine.
- Modem: 33,600 through DreamPi, round trip about 180 to 290 ms, FIND MATCH and a listed join through the relay. 393 of 7,947 packets lost, nearly all early.
- A modem player limits the match: 4 players without vehicles, 2 with them. Bots count. On-screen note: "Dial-up compatibility mode: vehicles update less often".
- The line can stop for about 12 seconds. The match now recovers and carries on (11 s stop, recovered, session passed 17 minutes). Pulling the phone line disconnects cleanly.

Menus and VMU:
- MP 0.30 menus: MULTIPLAYER asks the type first. CUSTOMISE: NAME, COLOUR, SEX. Failures show a pop-up with the reason.
- VMU 1 defaults to LEADERBOARD in a match and LOADOUT outside one. VMU 2 stays on CORTANA.
- Joining is a quick version check, not a game file check.
- Carnage report, names over nearby players, voices matching the Spartan's body.

Networking:
- Host authority: the host runs the game, guests send input, the host sends state. One non-blocking UDP socket, the same code over Broadband Adapter and modem.
- Signed directory: the game checks the list's signature against a key pinned in the image.
- Hosted relay and gateway on a small server. No player's PC serves anything.
- Sign-up is open to anyone, with per-address and daily limits.

Fixes that made it playable:
- Online freezes: a race in Flycast's Broadband Adapter receive path. Use a Flycast with the upstream fix (PR #2569). v2.7 doesn't have it.
- Stuck joins, a guest held at spawn, a silent match with missing art (disc read race during map load, images now retry).
- Modem login and speed: real frames wait for room rather than being dropped.
- Backing out of hosting now removes the listing in about 3 seconds.
- The match list on a modem: the server's closing packet could arrive ahead of its reply and the list failed. Requests no longer ask the server to close.
- Graphics memory: match vertex bank down to 1,920 KB, half-size sky in matches. Lowest free 522 KB with 5 bots on Blood Gulch in a short Flycast fight, above the 448 KB reserve. Main RAM: about 583 KB back.

Known issues:
- Warthog gun as a guest: the AI may fire it, and the sound was silent in one console run.
- A guest can see a few black frames at first spawn.
- Missing textures on a guest (minimap, fort sides): seen once on a real Dreamcast, gone on the next load. Cause unknown.
- Graphics memory has only been measured in short fights, and only on Blood Gulch since the half-size sky. Maps with skies that can't be halved keep them full size.
- A human can share a shade with a bot. Cobalt reads pale on the body.
- Guests hear the quiet death cry only, and no cry from bots.
- No mid-match join and no host migration.
- A real Dreamcast has only played on a modem against a PC host on the same network, not across the internet, against another console, or as a host others joined. Slower lines than 33,600 aren't tested.
- Packet loss on a modem can be felt, mostly early in a session. Cause unknown.
- A keyboard with no mouse can't fire: fire is the left mouse button.
- Everyone needs the same build. Web players reload the page.

Test / QA tooling:
- Test images print match data to serial once a second. `tools/net/session_report.py` reads a session's logs.
- `make mp-disc` checks every staged file and stops on a stale directory config.
- Web page: Download diagnostics.

## v0.55 b10 -- MP 0.30

Multiplayer:
- OFFLINE (BOTS) is the first MULTIPLAYER choice: you against bots on this console, no network.

Campaign:
- The Maw, ending cutscene: the Chief is in the Longsword cockpit shots.

## v0.55 b8 -- MP 0.30

Multiplayer:
- MULTIPLAYER asks the type first: FIND MATCH, LOCAL (LAN), HEAD-TO-HEAD (IP). PC Crossplay switch on the first two.
- LAN has an experimental Xbox setting: it searches and lists what answers. This build cannot join them.
- Failures show a pop-up with the reason.
- Carnage report at the end of a match.
- Names over nearby players' heads. Teammates get a chevron.
- Death and pain voices match the Spartan's body.
- Saira for names, carnage report and scoreboard.
- Flags have a red or blue cloth strip.
- Midship, Lockout, Cyclotron: ambient sound.
- Far trees and plants on Blood Gulch, Battle Creek, Sidewinder are meshes, no flat crosses.
- Vehicle sounds. Dropped weapons lie flat.
- Bots pick up camouflage and turn see-through. Bullets wear it off.

Campaign:
- Pillar of Autumn: sun flare no longer shines through the hull in cutscenes.

## v0.55 b6 -- MP 0.20

- Campaign and multiplayer on one disc.
- Menus redone: small dark panel, Saira, one text size.
- MAIN: CAMPAIGN, MULTIPLAYER, OUTPOST FIREFIGHT, EXTRAS, SETTINGS, CREDITS. EXTRAS: ONI DATABASE, DISCOGRAPHY, THEATRE.
- CUSTOMISE: NAME, COLOUR, SEX, 18 armour shades.
- GAME TYPE: Slayer, Team Slayer, King of the Hill, Crazy King, CTF, Oddball, Race. GAME OPTIONS pages.
- Flag and ball drawn. Teleporters. Rocks are meshes. Blood Gulch and Battle Creek grass fixed.

## v0.5.5 -- Build 1

- New title scene. DOSSIER menu theme in Saira.
- First-run page: pick Performance, Balanced, Fidelity or Xtreme.
- Fidelity retuned: draw distance 75 %, object distance 73 m, FOV 60, ripples and tinted chrome on.
- DYNAMIC and DYNAMIC (STRONG) for object detail and draw distance.
- Flashlight Sensitivity in Video. AGE default 35. MIP BIAS 0.75 (not on Pillar of Autumn).
- Pelican and Warthog hulls stay sharp. Warthog glass clear centre, veiled edges.
- Far rocks are meshes. Sun glow and lens flare on four levels.
- Longsword rebuilt. Halo ground spots and cave panel fixed. Pause objective text no longer cut off.
- 343 Guilty Spark: Flood come in waves in the lab. Pelican in that scene.
- Keyes opening scene in. Credits: Header and Typeface lines.
