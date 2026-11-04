# Multiplayer index

Halo 2 war games as arenas, modem netplay design. One row per item. Detail files agent-only, in docs/archive/multiplayer/ (link in last column).

| ID | Name | Short description | Status | Date | Detail |
|---|---|---|---|---|---|
| F-PVP-DCE-DIRECTORY | DCE authenticated directory response | Typed response + actual native crypto provider, unlinked; TLS/UI open | PARTLY | 2026-11-04 | [Checkpoint](../archive/multiplayer/DCE_DIRECTORY_REQUEST.md) |
| F-PVP-VMU-LEADERBOARD | VMU match leaderboard | Readable live kills, deaths and K/D in the existing VMU art direction; separate demo track | CODED | 2026-11-04 | [Plan](../archive/multiplayer/PVP_MODERN_PLAN.md#separate-track-vmu-multiplayer-leaderboard-2026-11-04) |
| MP-01 | H2b: Halo 2 multiplayer maps as OUTPOST arenas (WAR GAMES) | Halo 2 multiplayer maps as OUTPOST arenas (departure) | LIVING | 2026-10-27 | [H2B_WAR_GAMES.md](../archive/multiplayer/H2B_WAR_GAMES.md) |
| MP-02 | NETPLAY: Firefight co-op over the Dreamcast modem (feasibility and design, no code) | Dreamcast modem co-op design; no code | LIVING | 2026-10-26 | [NETPLAY.md](../archive/multiplayer/NETPLAY.md) |
| MP-03 | MULTIPLAYER disc 3 port plan: Slayer, Team Slayer, 7 bots, 3 maps | OpenCE rules per layer, gaps, bot design, cost, slices; S1-S3 coded, S4 export | CODED | 2026-11-03 | [MP_PORT_PLAN.md](../archive/multiplayer/MP_PORT_PLAN.md) |
| MP-04b | MULTIPLAYER build guide (for the network developer) | How to bake, build and run the MP image, source map, rules, where the net code starts | LIVING | 2026-11-03 | [MULTIPLAYER_BUILD.md](../MULTIPLAYER_BUILD.md) |
| MP-04 | Disc 3 map picks (Scholar) | Blood Gulch, Hang 'Em High, Midship; H2 weapon swap; HEH no teleporters | DONE | 2026-11-02 | [MP_DISC3_MAP_PICKS.md](../archive/multiplayer/MP_DISC3_MAP_PICKS.md) |
| MP-05 | Midship Slayer layout for hand placement (Scholar) | Callout table, CE swaps, 16 respawn points; decoded H2 data beats it | DONE | 2026-11-02 | [MIDSHIP_LAYOUT.md](../archive/multiplayer/MIDSHIP_LAYOUT.md) |
| MP-06 | NET PROTOCOL: MULTIPLAYER wire format | v3 ready/load barrier, explicit v1/v2 compatibility, INPUT / SNAP and BBA / DreamPi budgets | PARTLY | 2026-11-03 | [NET_PROTOCOL.md](../archive/multiplayer/NET_PROTOCOL.md) |
| MP-07 | Network code: start here (for the network developer) | What works, what is not wired, file map, localhost demo, agreed design and cost, rules | LIVING | 2026-11-03 | [NET_START_HERE.md](../archive/multiplayer/NET_START_HERE.md) |
| MP-08 | MP percent log (MP version label) | Scholar + Parity percent per commit, Lead's MP version (0.M.P); the label in the MP image names | LIVING | 2026-11-03 | [MP_PERCENT.md](../archive/multiplayer/MP_PERCENT.md) |
| MP-09 | MP percent basis (Scholar) | 11 milestones with weights, count only booted and proven | LIVING | 2026-11-03 | [MP_PERCENT_BASIS.md](../archive/multiplayer/MP_PERCENT_BASIS.md) |
| MP-10 | DC baseline and OpenCE crossplay | DC host/join, native admission and corrected T/T+1 input stamps; gameplay integration pending | PARTLY | 2026-11-03 | [PVP_MODERN_PLAN.md](../archive/multiplayer/PVP_MODERN_PLAN.md) |
| MP-11 | Native tick scheduler | Bounded clock/life reset and completed-tick contract; unlinked, gameplay integration pending | CODED | 2026-11-04 | [NATIVE_TICK_SCHEDULER.md](../archive/multiplayer/NATIVE_TICK_SCHEDULER.md) |

| MP-READ | Admission read batching | 8KiB I/O, 2KiB CRC/cancel; stack separation and cost audit; runtime gate open | CODED | 2026-11-04 | [Detail](../archive/multiplayer/ADMISSION_READ_BATCHING.md) |
| F-NET-TRANSPORT | Lazy BBA registration correction | Driver referenced; lifecycle tests pass; user authorized implementation, budget risk to final PR and runtime fit OPEN | CODED | 2026-11-04 | [BBA_LAZY_REGISTRATION.md](../archive/multiplayer/BBA_LAZY_REGISTRATION.md) |

| MP-DIRECTORY-SERVICE | DCE discovery service | Signed registration, game-socket proof and optional authenticated device enrollment; source qualified, activation and paired gameplay open | CODED | 2026-11-04 | [Setup](../../tools/dce-directory-server/DCE_README.md), [Enrollment](../../tools/dce-directory-server/docs/DCE_DEVICE_ENROLLMENT.md) |

| MP-DIRECTORY-CLIENT | Signed DCE browser and advertising | TLS discovery, host endpoint proof and normal selected-match admission; source qualified, provisioning and runtime open | CODED | 2026-11-04 | [Runtime and costs](../archive/multiplayer/DIRECTORY_RUNTIME.md) |

| MP-DIR-DIAG | Publication diagnostics | Numeric phase/status/proof counters, cap8; source tests/review PASS, target/runtime pending | CODED | 2026-11-04 | [Detail](../archive/multiplayer/DIRECTORY_PUBLISH_DIAGNOSTICS.md) |
