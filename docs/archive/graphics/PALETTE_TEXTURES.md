# Banding, dither and paletted textures (research + audit findings)

Written for: dc-halo-lead, her (she sees stepped bands in smooth gradients on every VQ texture; people on X comment on it), dc-halo-parity.
Author: dc-halo-graphics, 2026-10-30. Status: RESEARCH + READ-ONLY AUDIT. No bake, no loader change before her approval of the comparison sheet.
Tool: `tools/assets/texture_audit.py` (read only: reads `assets_build/<map>/bitmaps.pak` and the retail tags, writes only to a scratch folder). Tracker row: F67.

## 1. Where the bands come from (measured on the opening frame's bitmaps)

The frame in her screenshot (a10 opening, the planet limb with a warm atmosphere glow) draws `sky\planets\threshold space` (tag 7): a 512 x 512 ARGB4444 VQ texture with mips, 89,430 B.
The source bitmap has 133 / 235 / 135 distinct red / green / blue levels; the shipped texture has **16 per channel**: ARGB4444 keeps 4 bits, and `convert_bitmaps.py pack_pixels` TRUNCATES
(`c >> 4`) instead of rounding. On top of that the VQ (one 256 entry codebook of 2 x 2 blocks shared by every mip level, entries stored in the same 4444 grid) cannot add precision: it only picks
which 16 level block is used, and a smooth gradient then needs more distinct flat blocks than the codebook has, so neighbouring blocks snap to the same entry. Both effects make long runs of one
colour: the measured mean horizontal run of identical colour in the smooth parts of that texture is 29.7 texels, the source's own run is 4.3. Every VQ texture (and every raw 4444 / 565 one)
has the same cause; the visible cases are the smooth ones: skies, planets, glows, fog ramps, soft HUD ramps.
Not the cause: mip level (the bands are in level 0), the a10_space BSP vertex colour path (that frame's glow is the planet bitmap).

## 2. Fix class 1: dither before the quantisation (bake only, no loader change)

Ordered (Bayer 8 x 8) dither of one LSB before rounding to the format grid, applied to every mip level BEFORE the VQ encoder (`vq_encode`), plus round-to-nearest packing. The decoded texture
keeps its format, size and bytes; the staircase turns into fine noise that the eye and the PVR's bilinear filter average out. Measured on the planet textures (same bytes as today):

| texture | variant | bytes | RMSE | smooth_rms (banding) | mean run |
|---|---|---|---|---|---|
| threshold space 512 | current (truncate + VQ) | 89,430 | 7.11 | 6.48 | 29.7 |
| | VQ, round only | 89,430 | 6.10 | 5.26 | 21.8 |
| | **VQ, dither before** | 89,430 | 7.59 | **2.60** | **1.3** |
| basis space 256 | current | 23,894 | 8.12 | 5.26 | 16.3 |
| | **VQ, dither before** | 23,894 | 9.49 | **2.38** | **1.0** |

`smooth_rms` is the RMS difference of the 7 x 7 blurred decoded and source texture over the source's smooth region (a staircase keeps its half step error, a dither averages out); `run`
is the mean horizontal run of one colour there. Dither raises the plain RMSE a little (noise) and removes the bands: it is a trade the eye makes in favour of the dither on gradients, which is
why gradient class textures only (detail textures keep the plain VQ: noise on a noisy texture costs VQ codebook entries for nothing).

## 3. Fix class 2: paletted textures (research; needs a loader change)

PowerVR2 facts (KallistiOS source in third_party, `pvr.h`, `pvr_pal.h`, `pvr_palette.c`, `pvr_regs.h`; hardware behaviour from the PVR2 documentation as I know it, marked where unverified):

* Formats `PVR_TXRFMT_PAL4BPP` (16 colours, 4 bits a texel) and `PVR_TXRFMT_PAL8BPP` (256 colours, 1 byte a texel). Twiddled only: KOS notes the palette selector bits coincide with the
  non-twiddled / stride bits ("you can't have a non-twiddled / strided texture that's paletted"). Our bitmaps are twiddled already.
* Palette RAM: **1024 entries**, each 32 bits (`PVR_PALETTE_TABLE_BASE` 0x1000, `pvr_set_pal_entry(idx 0..1023, value)`). Entry FORMAT is ONE global setting
  (`pvr_set_pal_format`: ARGB1555, RGB565, ARGB4444 or ARGB8888): every paletted texture in a frame shares it. With a 16 bit format only the low 16 bits are used; ARGB8888 gives full
  8 bit colour and 8 bit alpha, BUT KOS warns that rendering speed is about HALVED when a paletted texture with ARGB8888 entries is bilinear filtered (a fill cost, to be measured here).
* Banks: an 8 bpp texture selects one of **4 banks** of 256 entries (`PVR_TXRFMT_8BPP_PAL(0..3)`, bits 26:25), a 4 bpp texture one of **64 banks** of 16 (`PVR_TXRFMT_4BPP_PAL(0..63)`, bits 26:21).
  The two share the same RAM: 8 bpp bank b covers 4 bpp banks 16b .. 16b + 15. The palette is read at RENDER time, not when the polygon is submitted, so every paletted texture drawn in one
  frame needs its own entries to stay intact for the whole frame: **at most 4 different 8 bpp palettes (or 64 different 4 bpp ones, or a mix) in a frame.** Sharing one 256 colour palette between
  several textures (jointly optimised, e.g. all the skies of a map) is the way to get more than four 8 bpp textures on screen.
* Mip maps: the hardware supports mip chains on twiddled paletted textures. The byte layout of the small levels differs from the 16 bit table (our blobs carry the 6 byte pad before the 1 x 1
  texel); the 4 bpp and 8 bpp offsets are NOT verified here and need one hardware / Flycast test before any bake.
* Alpha: the alpha comes from the palette entry (1 bit in ARGB1555, 4 bits in ARGB4444, 8 bits in ARGB8888, none in RGB565), so translucent AND punch-through textures can be paletted; a
  gradient alpha (a glow) needs 4444 or 8888 palette entries. VQ and palettes do not combine (VQ is its own 16 bit codebook format).
* KOS API summary: `pvr_set_pal_format(PVR_PAL_*)`, `pvr_set_pal_entry(i, v)`, texture format flags `PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(bank) | PVR_TXRFMT_TWIDDLED`, upload of the index
  data through the existing `pvr_txr_load`.

What the port has today: nothing. `grep PAL8 / pvr_set_pal` over `src/` finds no use. The upload path is `level.c pvr_format()` (`colour[3]` + twiddled + VQ flags) feeding `pvr_poly_cxt_txr`, with
the texture bytes copied by `pvr_txr_load`; the pool accounting (`texcap.h`, `texture_for`) counts `e->size`.

What would change, if she approves the palette path:
* DCBM entry (`convert_bitmaps.py` header, `src/level.c pak_texture`): `fmt` gets 4 = PAL8 and 5 = PAL4 (flags keep twiddled + mips); the blob starts with the palette (256 x 4 B or 16 x 4 B,
  in the global format), then the index data (smallest mip first). `pak_texture` already carries side, flags, mips; the loader reads the palette at upload.
* Runtime: a palette bank allocator (4 x 256 entries, or the 4 bpp banks), the palette entries written when the texture goes resident, released when it is evicted, `pvr_format()` returning the
  paletted flags with the bank; one `pvr_set_pal_format` call at init; the gallery viewer, HUD sheets, env probe and the texcap accounting touch `fmt` and need checking.
* Bytes (with the 4/3 mip chain, palette ARGB8888, KB = 1024):

| side | raw 565 / 4444 | PAL8 | PAL4 | VQ (today) |
|---|---|---|---|---|
| 128 | 43,690 | 22,869 | 11,003 | 7,510 |
| 256 | 174,762 | 88,405 | 43,754 | 23,894 |
| 512 | 699,050 | 350,549 | 174,826 | 89,430 |

PAL8 is 3 to 4 times VQ, half of raw: it is a hero-texture tool (a planet, a sky, the Chief's base map), not an all-textures tool; VQ with dither stays the bulk answer.

## 4. Which texture classes are candidates, and the order of work

1. **Gradient class (skies, planets, glows, fog ramps, soft UI ramps): dither before VQ (bake only).** Zero bytes, zero loader work, one converter change. First.
2. **Hero gradients where 8 bit colour is visible (the planet and the sky of the opening, the Chief's base map in cutscenes): PAL8 with an ARGB8888 palette**, 1 palette bank each, at most
   3 per scene. Needs the loader work and the hardware test of the paletted mip layout and of the ARGB8888 filtering cost. Second, only if the dither sheet does not satisfy her.
3. **Small ramps (UI, fog density): PAL4 or raw 565 with dither** where a texture is tiny; palettes cost bank pressure, so only if measured to matter.
4. **Detail / noisy textures (walls, ground, props): keep VQ**, no dither (noise does not show, the dither costs codebook entries).

## 5. Audit results (`texture_audit.py`, maps a10, a30, a50 = T&R; read only, nothing written under assets_build)

Per bitmap of the bake (pak data index < 16, square, 1555 / 565 / 4444): candidates current, VQ round-to-nearest, VQ with ordered dither BEFORE the quantiser, raw dithered 565 / 4444, PAL8 and PAL4 (dithered,
palette by k-means). Entries that are not a plain resample of the source (env sphere maps, vehicle / tint / first person bakes: current RMSE over 25) are listed but not ranked (a10 144, a30 54, a50 69).
VQ candidates are offered only for entries that are VQ today (HUD art stays raw on purpose). Gradient class = at least 35 % of the texels smooth (a gradient below 1.5 grey levels a texel).

| map | ranked bitmaps | gradient class | improved by the best no-loader-change choice | mean banding (smooth_rms) of those: today -> best | bytes today -> best (no loader change) |
|---|---|---|---|---|---|
| a10 | 509 | 342 | 321 | 1.74 -> 0.55 | 3,185,966 -> 3,185,966 (0) |
| a30 | 488 | 321 | 291 | 1.42 -> 0.53 | 2,974,660 -> 2,974,660 (0) |
| a50 (T&R) | 510 | 353 | 326 | 1.41 -> 0.55 | 3,341,608 -> 3,341,608 (0) |

Findings:

1. **The no-loader-change fix costs no bytes anywhere**: VQ with dither (or round-to-nearest where the dither buys nothing) has the same blob size as today's VQ; raw entries keep their 2 bytes a texel.
   About two thirds of the bitmaps (the gradient class, roughly 300 of 500 per map) improve, cutting the banding measure by about 65 %. The per-texture rule (smaller of `smooth_rms + 0.25 RMSE`)
   picks dither for 165 to 203 textures per map and plain rounding for 233 to 239; the planets, skies, glows and soft panels are the dither ones. VRAM and disc delta: **0 bytes** on a10, a30 and T&R.
2. **The truncation matters on its own**: rounding to nearest instead of `c >> 4` / `c >> 3` halves the error of every bitmap and removes the dark bias (it was already done for the sky cloud composites,
   `pack_pixels_rounded`).
3. **PAL8 is a hero tool**: for the three most banded gradient bitmaps of a map it removes the banding almost completely (smooth_rms 0.2 to 0.9) at +15 KB each (128 px, +46 KB for three on a10 / a30);
   on T&R the worst is a 512 px `ring night` (+261 KB: not affordable at 92 % VRAM, a 256 px or a shared palette instead). Needs the loader work of section 3 and the hardware test.
4. **The 24 pass k-means is not the limit**: the VQ codebook entries live in the texture's own 4444 / 565 grid; more passes or entries cannot add colour levels, only dither or a palette can.

Comparison sheet for verification eye (a10, eight textures: planet, planet, space sky, glow, wall panel gradient, wall detail, UI ramp, character): source | current | best the loader can show today
(same bytes) | PAL8, each also brightened (gamma 0.5) to expose the steps: in the graphics scratch folder `texaudit/sheet_banding.png` (numbers in `sheet_banding.json`). Reading it: today's planet
shows blocky dark patches and long steps; the dithered VQ replaces them with fine noise at identical bytes; PAL8 is nearly the source. The dither noise is visible in the brightened rows only.

Open before any bake: chosen on the sheet; the ordered dither pattern vs an error diffusion (a serpentine Floyd-Steinberg needs numba or C to run in reasonable time: not done); a perceptual
(Lab / gradient weighted) k-means was not tried; PAL8 mip layout and the ARGB8888 palette filtering cost need one hardware / Flycast check.

## 6. Window plan, the alpha rule and what was built (2026-10-30, after her "approved across the board" and the condition "as long as it doesn't affect transparency culling")

* **Window 1 (b5), bake only:** the dither in `convert_bitmaps.py`: opaque RGB565 textures in the smooth gradient class (`dither_vq_choice`: today's pack / round / ordered dither, same VQ, same blob size, chosen by the
  measured banding); blended ARGB4444 gradients through the ALPHA LOCKED VQ (`vq_encode_alpha_locked`, flag `DITHER_BLENDED`, False until parity passes the planets / glows / soft panels cluster). Alpha is never
  touched: a 565 texture has no alpha plane; the locked VQ keeps every 2 x 2 block's alpha pattern from today's clustering and re-clusters only the colour inside each pattern group, groups with a fully
  transparent texel keep today's entries and colours (edge / bleed unchanged). Asserted in the baker (decoded alpha plane equals today's) and by `tests/test_dither_bake.py`. ARGB1555, cutouts, glass, foliage,
  decals, HUD, detail, env, bump, lightmap, Chief and vehicle bakes are not eligible. Scratch evidence (a10, a30, a50): alpha plane identical on all 71 changed textures that have transparency, 0 flips, 0
  ARGB1555 textures changed, blob sizes identical, banding down in every cluster (docs/plans/FEATURE_GAPS.md F67 has the table).
* **Window 2 (b6), loader + bake:** PAL8 for hero textures, one palette per alpha level where the alpha must stay exact (parity's measurement: only a palette split per 4-bit alpha level keeps a DXT3 source's alpha
  exactly), threshold space at 512 only if the a10 opening scene's VRAM row has the room, otherwise 256; basis space 256; try one shared palette for the two. Open: the palette entry format (the hardware has ONE
  global format: ARGB4444 entries cap colour at 4 bits, ARGB8888 keeps 8 bit colour at the filtered-fill cost), the paletted mip layout (one hardware / Flycast check), the bank allocator and the DCBM fmt 4 / 5
  palette block (section 3).

## 7. Window 3: the blended gate (2026-10-31, parity PASS, powervr)

Window 1 baked the opaque RGB565 gradients only; the blended ARGB4444 textures (planets, rings, glows, soft panels, props) waited for the alpha locked VQ (section 6) to be proven on the real
entries. Evidence (scratch bake of a10, a30, a50 against the shipped paks, tools/assets/convert_bitmaps.py as patched): 256 VQ ARGB4444 entries visited, 71 excluded, 44 take the path (6 sky, 38 others);
the decoded alpha of every texel of every mip level is today's on all 44 (0 texels changed, 0 flips of 0 <-> > 0 or 15 <-> < 15), every blob has today's size, banding is down on all 44.

The gate (`dither_vq_blended_choice`, `blended_excluded`, `alpha_tested_bitmaps`, `flow_bitmaps`):

* a bitmap under `sky\` (planets, rings, fog bands: only 3-7 % of their texels sit between clear and opaque, so the old 20 % gate never let them in) takes the path when at least 15 % of its visible
  texels (alpha >= 16) are smooth (`DITHER_SKY_SMOOTH`); the colour RMSE may rise (the dither trade maintainers approved by eye: +0.5 to +1.1 on the planets);
* every other 4444 bitmap keeps the section 6 gate (>= 20 % between, >= 35 % of the texels smooth) and a candidate may not raise the visible-texel colour RMSE by more than 0.5 (`DITHER_RMSE_RISE`);
  the choice among today / round / dither is still the lowest banding score, today's blob when nothing beats it;
* never: the mask words (`dither_excluded`), decals (path part `decal`, `\decals`, `bullet holes`), the base map of an alpha tested shader environment (flag bit 0), a flowing or sliding map (both maps
  of every river / waterfall / coolant chicago, `convert_bsp.river_flow`, and every map a chicago / generic shader animates, `texanim.map_animates`), and a scrolled copy (`offset` in the name: the
  c_dropship `shield offset`, `energy tendril offset`). A fixed Bayer grid shimmers under a slide; they wait for PAL8.

Excluded by the gate and listed for PAL8 (window 2 of section 6): a30 `river_*` (6 bitmaps), the waterfall and d20 coolant pictures, the decals. Still stepped after the dither: a50 `threshold night`'s
dark side (a flat patch; only PAL8 per alpha level removes it: parity measured dE 1.5 with exact alpha). The dither is the interim, PAL8 replaces it where it lands.
