# Multiplayer index

Halo 2 war games as arenas, modem netplay design. One row per item. Detail files agent-only, in docs/archive/multiplayer/ (link in last column).

| ID | Name | Short description | Status | Date | Detail |
|---|---|---|---|---|---|
| MP-01 | H2b: Halo 2 multiplayer maps as OUTPOST arenas (WAR GAMES) | Halo 2 multiplayer maps as OUTPOST arenas (departure) | LIVING | 2026-10-27 | [H2B_WAR_GAMES.md](../archive/multiplayer/H2B_WAR_GAMES.md) |
| MP-02 | NETPLAY: Firefight co-op over the Dreamcast modem (feasibility and design, no code) | Dreamcast modem co-op design; no code | LIVING | 2026-10-26 | [NETPLAY.md](../archive/multiplayer/NETPLAY.md) |
| MP-03 | MULTIPLAYER disc 3 port plan: Slayer, Team Slayer, 7 bots, 3 maps | OpenCE rules per layer, gaps, bot design, cost, slices; S1-S3 coded, S4 export | CODED | 2026-11-03 | [MP_PORT_PLAN.md](../archive/multiplayer/MP_PORT_PLAN.md) |
| MP-04b | MULTIPLAYER build guide (for the network developer) | How to bake, build and run the MP image, source map, rules, where the net code starts | LIVING | 2026-11-03 | [MULTIPLAYER_BUILD.md](../MULTIPLAYER_BUILD.md) |
| MP-04 | Disc 3 map picks (Scholar) | Blood Gulch, Hang 'Em High, Midship; H2 weapon swap; HEH no teleporters | DONE | 2026-11-02 | [MP_DISC3_MAP_PICKS.md](../archive/multiplayer/MP_DISC3_MAP_PICKS.md) |
| MP-05 | Midship Slayer layout for hand placement (Scholar) | Callout table, CE swaps, 16 respawn points; decoded H2 data beats it | DONE | 2026-11-02 | [MIDSHIP_LAYOUT.md](../archive/multiplayer/MIDSHIP_LAYOUT.md) |
| MP-06 | NET PROTOCOL: MULTIPLAYER wire format | Header, messages, INPUT / SNAP, reasons, timers, BBA / modem budget (src/net_proto.h, net_input.h, net_snap.h) | CODED | 2026-11-03 | [NET_PROTOCOL.md](../archive/multiplayer/NET_PROTOCOL.md) |
| MP-08 | MP percent log (MP version label) | Scholar + Parity percent per commit, Lead's MP version (0.M.P); the label in the MP image names | LIVING | 2026-11-03 | [MP_PERCENT.md](../archive/multiplayer/MP_PERCENT.md) |
| MP-09 | MP percent basis (Scholar) | 11 milestones with weights, count only booted and proven | LIVING | 2026-11-03 | [MP_PERCENT_BASIS.md](../archive/multiplayer/MP_PERCENT_BASIS.md) |
| MP-07 | Network code: start here (for the network developer) | What works, what is not wired, file map, localhost demo, agreed design and cost, rules | LIVING | 2026-11-03 | [NET_START_HERE.md](../archive/multiplayer/NET_START_HERE.md) |
| MP-10 | MP phase 2: all maps, 1:1 modes + settings, provisional LAN | Her orders 11-03: map port, mode parity, LAN; section map for the files below | LIVING | 2026-11-03 | [MP_PHASE2.md](../archive/multiplayer/MP_PHASE2.md) |
| MP-11 | MP user notes 1 (her b3 play) + Lead plan | Her 11-03 notes in P0 / P1 / P2 order, shots 106 / 107 | LIVING | 2026-11-03 | [MP_USER_NOTES_1.md](../archive/multiplayer/MP_USER_NOTES_1.md) |
| MP-12 | MP parity gaps: engine vs OpenCE game_engine*.c | C / H / ADAPT / DEPARTURE table (Parity, docs only) | LIVING | 2026-11-03 | [MP_PARITY_GAPS.md](../archive/multiplayer/MP_PARITY_GAPS.md) |
| MP-13 | MP modes + settings parity (Parity) | OpenCE game_engine*.c vs port, per mode and setting | LIVING | 2026-11-03 | [MP_MODES_PARITY.md](../archive/multiplayer/MP_MODES_PARITY.md) |
| MP-14 | MP settings inventory: every custom-game setting of OpenCE | Spinner order, group per screen, PC-only extras | LIVING | 2026-11-04 | [MP_SETTINGS_INVENTORY.md](../archive/multiplayer/MP_SETTINGS_INVENTORY.md) |
| MP-15 | Xbox retail game types and default variants (Scholar) | 26 builders, five categories, menu content for the 1:1 pass | LIVING | 2026-11-03 | [MP_XBOX_VARIANTS.md](../archive/multiplayer/MP_XBOX_VARIANTS.md) |
| MP-16 | MP map inventory: CE MP maps + Halo 2 maps held (Scholar) | 13 Xbox CE maps on her ISO plus the Halo 2 arenas | DONE | 2026-11-03 | [MP_MAP_INVENTORY.md](../archive/multiplayer/MP_MAP_INVENTORY.md) |
| MP-17 | MP pickups and vehicles per map (Scholar) | Real CE netgame rows vs her b3, per map | DONE | 2026-11-03 | [MP_PICKUPS_CE.md](../archive/multiplayer/MP_PICKUPS_CE.md) |
| MP-18 | MP disc split numbers (Junior) | Disc 3 is not full: 17.3 % free is mkdcdisc padding, real sectors | DONE | 2026-11-03 | [MP_DISC_SPLIT.md](../archive/multiplayer/MP_DISC_SPLIT.md) |
| MP-19 | MP mode spec: Capture the Flag (Parity) | CTF, CTF Pro, Iron CTF; F15.mode8 | CODED | 2026-11-04 | [MP_MODE_CTF.md](../archive/multiplayer/MP_MODE_CTF.md) |
| MP-20 | MP mode spec: King of the Hill + Team King (Parity) | King, Crazy King, Team King; F15.mode5 | CODED | 2026-11-04 | [MP_MODE_KING.md](../archive/multiplayer/MP_MODE_KING.md) |
| MP-21 | MP mode spec: Oddball family (Parity) | Oddball, Team Oddball and four variants as logic; F15.mode6 | CODED | 2026-11-04 | [MP_MODE_ODDBALL.md](../archive/multiplayer/MP_MODE_ODDBALL.md) |
| MP-22 | MP mode spec: Race family (Parity) | Race, Rally, Team Race, Team Rally; F15.mode7 | CODED | 2026-11-04 | [MP_MODE_RACE.md](../archive/multiplayer/MP_MODE_RACE.md) |
| MP-23 | MP mode art: flag, ball, hill (Parity) | Xbox tag data, what OpenCE draws, HUD / radar / nav; F15.mode15 | LIVING | 2026-11-04 | [MP_MODE_ASSETS.md](../archive/multiplayer/MP_MODE_ASSETS.md) |
| MP-24 | MP carnage report + scoreboard spec (Parity) | Copy of OpenCE's postgame report, full screen; F15.e | CODED | 2026-11-04 | [MP_CARNAGE_SPEC.md](../archive/multiplayer/MP_CARNAGE_SPEC.md) |
| MP-25 | MP announcer events per game type (Scholar) | CE and H2 events, lore and data only; F15.ann | LIVING | 2026-11-03 | [MP_ANNOUNCER.md](../archive/multiplayer/MP_ANNOUNCER.md) |
| MP-26 | MP bot and player names (Scholar) | 7 bot names + human default, max 10 characters | DONE | 2026-11-03 | [MP_BOT_NAMES.md](../archive/multiplayer/MP_BOT_NAMES.md) |
| MP-27 | MP bot personalities (Scholar) | How humans play CE Slayer, as a bot personality table | DONE | 2026-11-03 | [MP_BOT_PERSONALITIES.md](../archive/multiplayer/MP_BOT_PERSONALITIES.md) |
| MP-28 | MP bot mood lines (Scholar) | Chat lines per mood, 28 characters max, data only | DONE | 2026-11-03 | [MP_BOT_CHAT.md](../archive/multiplayer/MP_BOT_CHAT.md) |
| MP-29 | Spartan colours and a female Spartan (Scholar) | 18 CE armour shades from profile_color_table | DONE | 2026-11-03 | [MP_SPARTAN_COLOURS.md](../archive/multiplayer/MP_SPARTAN_COLOURS.md) |
| MP-30 | NETPLAY spike: provisional LAN, two Flycast (Junior) | Feasibility only, verdict block, no game code | DONE | 2026-11-03 | [NETPLAY_SPIKE.md](../archive/multiplayer/NETPLAY_SPIKE.md) |
| MP-31 | NETPLAY test plan: 1-on-1 on Midship (Parity) | Roles and setup for the day the net code is approved | LIVING | 2026-11-03 | [NETPLAY_TEST_PLAN.md](../archive/multiplayer/NETPLAY_TEST_PLAN.md) |
| MP-32 | OpenCE replication model | Reference for the netplay spike; lockstep vs host-authoritative | LIVING | 2026-11-03 | [OPENCE_REPLICATION_MODEL.md](../archive/multiplayer/OPENCE_REPLICATION_MODEL.md) |
