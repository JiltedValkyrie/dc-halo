# Normal map test sheet (real Dreamcast, PARITYTEST image)

Goal: decide if the normal map stays in the release. Decision about 8 December.

Two parts:
- Part 1, yours: the PARITYTEST image on the real Dreamcast. It shows the numbers on screen and has the NORMAL MAP PASSES setting. Everything below up to "Memory" is this part.
- Part 2, Parity's: memory, from a release image. Nothing for you to photograph.

The release image shows no frame numbers and has no passes setting. There, NORMAL MAPS on means BEST 4 on c20 and the single-pass version on every other map. So on c20, BEST 4 is what players get: it is the setting that decides. 8 and BEST 2 exist only in the PARITYTEST image, for comparison.

## Before you start
- Real Dreamcast with GDemu. Emulator does not count.
- Flashlight ON for every photo and video.
- Each spot: stand still 10 seconds, read the numbers on screen, take the photo with the numbers visible.
- Same spot and same aim for every setting, so the photos can be laid side by side.

## Camera (the designer's rules; without them he answers "cannot judge")
- Exposure and white balance locked by hand, the same for every setting of one spot. Auto exposure fakes a brightness difference.
- Tripod or propped phone, straight on to the TV. No flash, no zoom.
- The setting visible in the frame, or written on a card in the shot.
- File names: map_spot_setting (example: c20_wall1m_best4).

## Settings
- OFF = NORMAL MAPS off
- ON = NORMAL MAPS on
- c20 only, with NORMAL MAPS on, also NORMAL MAP PASSES: 8, BEST 4, BEST 2

## Photos (tick when taken)

### c20 (four settings: OFF, then ON with passes 8, BEST 4, BEST 2)
| # | Spot | OFF | 8 | BEST 4 | BEST 2 |
| --- | --- | --- | --- | --- | --- |
| 1 | Corridor wall, 1 metre away (wall fills the screen) | [ ] | [ ] | [ ] | [ ] |
| 2 | Same wall, 3 metres away | [ ] | [ ] | [ ] | [ ] |
| 3 | Same wall, 5 metres away | [ ] | [ ] | not needed | not needed |
| 4 | A fight, enemies on screen (numbers only, not judged for look) | [ ] | [ ] | [ ] | [ ] |

### b40
| # | Spot | OFF | ON |
| --- | --- | --- | --- |
| 5 | Metal plate floor at your feet | [ ] | [ ] |
| 6 | Generator panel wall, 1 metre away | [ ] | [ ] |
| 7 | Outdoor cliff | [ ] | [ ] |
| 8 | A fight, enemies on screen (numbers only, not judged for look) | [ ] | [ ] |

### d40
| # | Spot | OFF | ON |
| --- | --- | --- | --- |
| 9 | One corridor, wall 1 metre away | [ ] | [ ] |

### a10
| # | Spot | OFF | ON |
| --- | --- | --- | --- |
| 10 | One corridor away from the bridge screens, wall 1 metre away (never the screens themselves) | [ ] | [ ] |

Total: 26 photos.

## Videos (10 seconds each)
c20, spot 1: hold the stick fully to one side for the whole 10 seconds, the same way every time.
- [ ] c20, OFF (needed to tell the camera's own shimmer from real flicker)
- [ ] c20, 8
- [ ] c20, BEST 4
- [ ] c20, BEST 2

b40, spot 5: walk slowly across the metal plate floor.
- [ ] b40 floor, OFF
- [ ] b40 floor, ON

Flicker and layers fighting each other only show while moving, so these matter.

## Memory (no photo from you)
Memory is judged on the release build, not this test image, and the release image shows no memory numbers on screen. Parity reads them from the serial log of a release image boot (LOADRAM, HEAP after load, VRAM LEDGER, UPFAIL) and writes them down, with NORMAL MAPS off and on, for every map where the normal map ships: c20, b40, d40, a10, a50, d20, b30, c10, a30. Your photos are only for FRAME, GPU, detail, NM and the look.

| Map | Free after load, OFF | Free after load, ON | Video memory free, OFF | Video memory free, ON | Failed uploads |
| --- | --- | --- | --- | --- | --- |
| c20 (ON = BEST 4, as shipped) |  |  |  |  |  |
| b40 |  |  |  |  |  |
| d40 |  |  |  |  |  |
| a10 |  |  |  |  |  |
| a50 |  |  |  |  |  |
| d20 |  |  |  |  |  |
| b30 |  |  |  |  |  |
| c10 |  |  |  |  |  |
| a30 (least VRAM room) |  |  |  |  |  |

"Free after load" = HEAP after load free; Parity also writes the largest block and the reserve printed by the VRAM LEDGER row for that load.

## Write down for each photo (all four are on screen; keep them in the photo too)
- FRAME: frame time in ms, with the worst value and hitches.
- GPU: screen ms.
- detail: ms. It mixes several things, so only compare ON against OFF at the same spot.
- NM (on the GPU row, test image only): passes / cap, peak, torch ms.

| # | Setting | FRAME ms | FRAME worst | GPU ms | detail ms | NM passes / cap | NM peak | NM torch ms | Felt slower? (y/n) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  |  |  |  |  |  |  |  |  |  |

## What you look for
- Does the picture stutter or slow with it ON, where it did not with it OFF?
- Do surfaces flicker or shimmer when you turn?
- Any visible squares or seams in the flashlight spot?
- Does BEST 4 or BEST 2 look worse than 8?

## Depth: does ON add depth over OFF? (your call, per map; the designer recommends)
Look at the OFF and ON photos of the same spot side by side. Tick one.

| Map | What ON is | Yes | Barely | No |
| --- | --- | --- | --- | --- |
| c20 | BEST 4 | [ ] | [ ] | [ ] |
| b40 | single pass | [ ] | [ ] | [ ] |
| d40 | single pass | [ ] | [ ] | [ ] |
| a10 | single pass | [ ] | [ ] | [ ] |

a30, a50, b30, c10 and d20 (single pass) have no spot in the photo set. They get no depth answer from this test, so Lead decides how they are ruled: with the photographed single-pass maps, or by a look from you.

No depth gain on a map = that map loses the option, even if the cost passes. Cost without gain is a no.

## How it is judged (proposal, not final)
- Cost with ON, compared with OFF at the same spot: usual frame at most 1.0 ms slower, worst frame at most 3.0 ms slower, and no drop in smoothness. One spot failing fails that setting.
- Memory (release build, Parity's numbers): at least 2 MB free after load on every map, video memory free not under the reserve the log prints for that load, no failed uploads. Any map under = sent back.
- Look: the decision is yours. The designer only gives a recommendation, by this rule: YES if the wall relief reads in the flashlight spot, no square, seam or band at its edge, no brightness jump against OFF, BEST 2 not visibly worse than 8 at 1 metre, and the ON video shows no flicker that the OFF video does not. NO if any of those fails. CANNOT JUDGE (blur, wrong exposure, no OFF match) does not count as a yes.
- Fail everywhere = the normal map is taken out and the OFF look ships.

## Notes for the team
- The normal map is a DEPARTURE from OpenCE (tracker row F-BUMP-RELIEF-SET): in OpenCE, rasterizer_xbox_environment.c:757-764 binds the bump map texture and its lighting is the lightmap radiosity fed to the combiner (about lines 826 and 907, enum bumped_radiosity about 222; Parity's reading), not a flashlight normal map.
- ON under test = the code as it is now: the live normal map over the SOFT baked relief (her final decision 2026-12-02), on the 9 maps in tools/assets/torch_bump.py MAPS. Lead pins the test image in the tracker row; a relief or normal map change after that voids the look verdict. Keeping it on = Lead's call plus her yes, logged in docs/EXECUTIVEACTIONS.md on decision day.
- NORMAL MAP PASSES exists only in the PARITYTEST image (pvr_fx.h:36, menu.c:371). Release ON: nm_mode = MENU_NM_MULTI_DEFAULT (2 = BEST 4, menu.h:217; level.c:4249-4252, torch_c_cap 4) on the multi-pass list, which holds only c20 (torch_c_list, level.c); a10 a30 a50 b30 b40 c10 d20 d40 run the single dot3 pass.
- c20 cost verdict: BEST 4 against OFF is the shipping pair. 8 and BEST 2 only say whether a different default would be better; changing the default is a new decision.
- No new row in the release image (graphics freeze).
- Going in, the tracker's estimate says the a10 torch cost fails the 1.0 / 3.0 ms thresholds. It is unmeasured; the hardware run decides.
- Tracker row: F-NMAP-VIABILITY.
