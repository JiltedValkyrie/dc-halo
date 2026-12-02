# Normal map test sheet (real Dreamcast, PARITYTEST image)

Goal: decide if the normal map stays in the release. Decision about 8 December.

Two parts:
- Part 1, yours: the PARITYTEST image on the real Dreamcast. It shows the numbers on screen and has the NORMAL MAP PASSES setting. Everything below up to "Memory" is this part.
- Part 2, Parity's: memory, from a release image. Nothing for you to photograph.

The release image has no passes setting, and shows frame numbers only after DEBUG MODE is unlocked with the title code. There, NORMAL MAPS on means BEST 2 (your spec, 2 December: maximum 3, default 2). BEST 3 is in the PARITYTEST image to compare. 8 and BEST 4 are gone.

## Where the normal map still is (your rulings, 2 December)
| Map | Surfaces that keep it | How it is drawn |
| --- | --- | --- |
| c20 | metal plate floor, wall pattern | BEST 2, up to BEST 3 |
| d40 | poa-tile | BEST 2, up to BEST 3 |
| a50 | covenant circuits, covenant plate floor | BEST 2, up to BEST 3 |
| d20 | covenant circuits, covenant plate floor | BEST 2, up to BEST 3 |
| a30 | metal plate floor | BEST 2, up to BEST 3 |
| b40 | cliff wall, snow, metal plate floor | single pass only |

No normal map at all: a10, b30, c10. Every other surface lost it (the flat ones from the audit, plus caripace and the mothership hull on a50 / d20).

## Before you start
- Real Dreamcast with GDemu. Emulator does not count.
- Turn the numbers on: DEBUG > INFO > DEBUG INFO = VERBOSE.
- Flashlight ON for every photo and video.
- Each spot: stand still 10 seconds, read the numbers on screen, take the photo with the numbers visible.
- Same spot and same aim for every setting, so the photos can be laid side by side.

## Camera (the designer's rules; without them he answers "cannot judge")
- Exposure and white balance locked by hand, the same for every setting of one spot. Auto exposure fakes a brightness difference.
- Tripod or propped phone, straight on to the TV. No flash, no zoom.
- The setting visible in the frame, or written on a card in the shot.
- File names: map_spot_setting (example: c20_wall1m_best3).

## Settings
- OFF = NORMAL MAPS off
- ON = NORMAL MAPS on
- With NORMAL MAPS on, NORMAL MAP PASSES: BEST 2 (default), BEST 3 (maximum). b40 has no passes setting: it is OFF or ON.

## Photos (tick when taken)

### c20
| # | Spot | OFF | BEST 2 | BEST 3 |
| --- | --- | --- | --- | --- |
| 1 | Corridor wall, 1 metre away (wall fills the screen) | [ ] | [ ] | [ ] |
| 2 | Metal plate floor at your feet | [ ] | [ ] | [ ] |
| 3 | Same wall as spot 1, 3 metres away | [ ] | [ ] | [ ] |
| 4 | Same wall, 5 metres away | [ ] | [ ] | not needed |
| 5 | A fight, enemies on screen (numbers only, not judged for look) | [ ] | [ ] | [ ] |

### d40
| # | Spot | OFF | BEST 2 | BEST 3 |
| --- | --- | --- | --- | --- |
| 6 | The tiled surface (poa-tile), 1 metre away | [ ] | [ ] | [ ] |

### a50
| # | Spot | OFF | BEST 2 | BEST 3 |
| --- | --- | --- | --- | --- |
| 7 | Covenant circuits surface, 1 metre away | [ ] | [ ] | [ ] |
| 8 | Covenant plate floor at your feet | [ ] | [ ] | [ ] |

### d20 (same pictures as a50, so two settings are enough)
| # | Spot | OFF | BEST 2 |
| --- | --- | --- | --- |
| 9 | Covenant circuits surface, 1 metre away | [ ] | [ ] |
| 10 | Covenant plate floor at your feet | [ ] | [ ] |

### a30
| # | Spot | OFF | BEST 2 | BEST 3 |
| --- | --- | --- | --- | --- |
| 11 | Metal plate floor at your feet | [ ] | [ ] | [ ] |

### b40
| # | Spot | OFF | ON |
| --- | --- | --- | --- |
| 12 | Cliff wall, 1 metre away | [ ] | [ ] |
| 13 | Snow | [ ] | [ ] |
| 14 | Metal plate floor at your feet | [ ] | [ ] |
| 15 | A fight, enemies on screen (numbers only, not judged for look) | [ ] | [ ] |

Total: 38 photos.

## Videos (10 seconds each)
c20, spot 1: hold the stick fully to one side for the whole 10 seconds, the same way every time.
- [ ] c20, OFF (needed to tell the camera's own shimmer from real flicker)
- [ ] c20, BEST 2
- [ ] c20, BEST 3

b40, spot 14: walk slowly across the metal plate floor.
- [ ] b40 floor, OFF
- [ ] b40 floor, ON

Flicker and layers fighting each other only show while moving, so these matter.

## Memory (no photo from you)
Memory is judged on the release build, not this test image, and the release image shows no memory numbers on screen. Parity reads them from the serial log of a release image boot (LOADRAM, HEAP after load, VRAM LEDGER, UPFAIL) and writes them down, with NORMAL MAPS off and on, for every map that still carries a normal map. Your photos are only for FRAME, GPU, detail, NM and the look.

| Map | Free after load, OFF | Free after load, ON | Video memory free, OFF | Video memory free, ON | Failed uploads |
| --- | --- | --- | --- | --- | --- |
| c20 (ON = BEST 2, as shipped) |  |  |  |  |  |
| d40 (ON = BEST 2) |  |  |  |  |  |
| a50 (ON = BEST 2) |  |  |  |  |  |
| d20 (ON = BEST 2) |  |  |  |  |  |
| a30 (ON = BEST 2; least VRAM room) |  |  |  |  |  |
| b40 (ON = single pass) |  |  |  |  |  |

"Free after load" = HEAP after load free; Parity also writes the largest block and the reserve printed by the VRAM LEDGER row for that load.

## Write down for each photo (all four are on screen; keep them in the photo too)
- FRAME: frame time in ms, with the worst value and hitches.
- GPU: screen ms.
- detail: ms. It mixes several things, so only compare ON against OFF at the same spot.
- NM (on the GPU row, only on maps with a normal map): passes / cap, peak, torch ms.

| # | Setting | FRAME ms | FRAME worst | GPU ms | detail ms | NM passes / cap | NM peak | NM torch ms | Felt slower? (y/n) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  |  |  |  |  |  |  |  |  |  |

## What you look for
- Does the picture stutter or slow with it ON, where it did not with it OFF?
- Do surfaces flicker or shimmer when you turn?
- Any visible squares or seams in the flashlight spot?
- Does BEST 3 look better than BEST 2? Enough to be worth it?

## Depth: does ON add depth over OFF? (your call, per map; the designer recommends)
Look at the OFF and ON photos of the same spot side by side. Tick one.

| Map | What ON is | Yes | Barely | No |
| --- | --- | --- | --- | --- |
| c20 | BEST 2 | [ ] | [ ] | [ ] |
| d40 | BEST 2 | [ ] | [ ] | [ ] |
| a50 | BEST 2 | [ ] | [ ] | [ ] |
| d20 | BEST 2 | [ ] | [ ] | [ ] |
| a30 | BEST 2 | [ ] | [ ] | [ ] |
| b40 | single pass | [ ] | [ ] | [ ] |

No depth gain on a map = that map loses the option, even if the cost passes. Cost without gain is a no.

## How it is judged (proposal, not final)
- Cost with ON, compared with OFF at the same spot: usual frame at most 1.0 ms slower, worst frame at most 3.0 ms slower, and no drop in smoothness. One spot failing fails that setting.
- Memory (release build, Parity's numbers): at least 2 MB free after load on every map, video memory free not under the reserve the log prints for that load, no failed uploads. Any map under = sent back.
- Look: the decision is yours. The designer only gives a recommendation, by this rule: YES if the relief reads in the flashlight spot, no square, seam or band at its edge, no brightness jump against OFF, BEST 2 not visibly worse than BEST 3 at 1 metre, and the ON video shows no flicker that the OFF video does not. NO if any of those fails. CANNOT JUDGE (blur, wrong exposure, no OFF match) does not count as a yes.
- Fail everywhere = the normal map is taken out and the OFF look ships.

## Notes for the team
- The normal map is a DEPARTURE from OpenCE (tracker row F-BUMP-RELIEF-SET): in OpenCE, rasterizer_xbox_environment.c:757-764 binds the bump map texture and its lighting is the lightmap radiosity fed to the combiner (about lines 826 and 907, enum bumped_radiosity about 222; Parity's reading), not a flashlight normal map.
- ON under test = the live normal map over the SOFT baked relief (her final decision 2026-12-02), on the kept surfaces in the table above. Lead pins the test image in the tracker row; a relief or normal map change after that voids the look verdict. Keeping it on = Lead's call plus her yes, logged in docs/EXECUTIVEACTIONS.md on decision day.
- Lists (Lead, 2026-12-02; code-side torch_nm_drop, Senior's; no torch_bump.py MAPS edit, no rebake). Multi-pass, BEST 2 default / BEST 3 max: c20 {metal plate floor 1770, bump generic pattern 1776}, d40 {poa-tile}, a50 and d20 {covenant circuits, covenant plate floor}, a30 {metal plate floor}. Single dot3 only: b40 {cliff snow, cliff wall, metal plate floor} (no free palette bank). None: a10, b30, c10.
- Dropped (her ruling on the flat audit, 14 names): panel generic, metal flat generic, steel, burn panel scuff, tech rack plate, large lt steel, metal strips wide 1, metal strips wide, metal panels generator, b40_metal panels generator, panel strip, metal strips narrow, plus on a50 / d20 covenant rounded caripace and c_mothership2. Kept from the audit's faint band: b40_cliff_snow. Audit data: mean tilt 0.4 to 3.0 degrees on the dropped ones, 3.4 to 18.5 on the kept (snow 2.6).
- NORMAL MAP PASSES exists only in the PARITYTEST image (pvr_fx.h:36, menu.c:371). Release ON = BEST 2 (nm_mode = MENU_NM_MULTI_DEFAULT, menu.h:217, level.c; cap 3 and the default are Senior's code and the test image must carry them).
- Cost verdict on a multi-pass map: BEST 2 against OFF is the shipping pair; BEST 3 is the maximum, measured the same way. The 8-pass picture is a host reference only.
- NM numbers cost (Senior, measured sh-elf): release +236 B text, +4 B bss, 2 timer reads per torch chunk (her override of Parity's guard 2026-12-02); PARITYTEST +444 B text, +12 B bss.
- No new row in the release image (graphics freeze). Rows used (Senior): VERBOSE "FRAME x.xms busy % worst x.xms hitches" (0.5 s average), "GPU screen x.xms" with the NM text "NM passes/cap pk peak x.xms", "detail x.x" (mixes lightmap, reflections, self-illumination, fog and the normal map). Cells drawn and the end-of-load KB ledger are serial only.
- VRAM, Senior's figures (net vs today per map, if the bakes fit; Parity's memory gate owed): a10 -128 KB, b40 -192, d40 -72, b30 -32, c10 -24, c20 +16, a30 +16, a50 +32, d20 +32. A multi-pass bake happens only while 448 KB of VRAM stays free, else that surface stays on the single pass. Release resident RAM -1,152 B bss.
- a10 is out (her ruling: you cannot tell it has normal maps there); its bridge displays are untouched (display lock unchanged).
- Tracker row: F-NMAP-VIABILITY.
