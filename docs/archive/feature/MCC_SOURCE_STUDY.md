# MCC as an asset source: study (reference, no MCC data)

Status: study only, LIVING. Date: 2026-11-13. Owner: Junior. Policy: Xbox stays the source for now; no MCC asset step ships. Nothing here is copied from MCC: counts, formats and one hash only.

## Policy (Lead, from the user)

- The disc points people at buying MCC; it never ships MCC data.
- Anniversary is the same game: same dialogue and code, a graphics layer on top, a live old/new switch (user playtest, not hash-verified).
- Multiplayer must work, so tags stay identical to the Xbox set.
- Stick to Xbox for now: no more MCC asset work, no Halo 2 MCC reading. The BSP step (F-MCC-BSP) is held uncommitted, inert, sister-repo only. Subtitle bake and PT-BR menu join (sister) stay optional and inert.

## Layout (Halo 1)

| Item | Finding |
|---|---|
| Maps | `halo1/maps/*.map`, cache version 13, body NOT compressed (Xbox: version 5, zlib after 0x800), build 01.03.43.0000 (Xbox 01.10.12.2276) |
| Tag memory base | 0x50000000 (Xbox 0x803A6000); tag index header words and 32-byte tag entries as Xbox |
| Resource maps | `bitmaps.map` 185 MB (1,818 resources); `custom_edition/` holds CE PC resource maps (bitmaps 123 MB, 1,706 resources; sounds, loc) |
| Remastered | `prebuild/paks/<map>.s3dpak` + `.imeta/.fmeta` (31 maps, a10 76 MB), `sound/pc/*.fsb` (FMOD, 3.7 GB), `lst.bin` name lists |
| UNVERIFIED | which set the game loads when, the classic/remastered switch |

## Tag identity

longest: MCC 2,313 tags, Xbox 1,696. `mod2` 53 vs `mode` 46 (all 46 Xbox model paths exist in MCC), bitm 430 vs 337, snd! 332 vs 314, effe 350 vs 318. MP: all 13 Xbox CE MP maps exist in MCC, plus deathisland, dangercanyon, gephyrophobia, icefields, infinity, timberland (19). MP tags must match the Xbox tags index for index (Parity), so MCC tag data is never used in an MP match.

## Per asset type

| Type | Result | Effort |
|---|---|---|
| BSP | PROVEN identical on longest. Counts equal (2 lightmaps, 63 materials, 2,319 surfaces, 1,069 nodes, 363 leaves, 3,746 leaf surfaces, 1 cluster, 9 collision materials, 1,227 pathfinding surfaces, 3,832 rendered and 3,455 lightmap vertices), bounds identical, rendered position and uv bit-identical (max diff 0.0), surface triples identical, lightmap uv within 3e-5. The Invader schema reads it unchanged. Vertex block at file 0x800: 56 B rendered rows, 20 B lightmap rows (Xbox: 32 B + 8 B packed). Floats do not re-pack to the Xbox 11-11-10 bits, so normals stay Xbox. Feeding MCC rows through convert_bsp gives a byte-identical `.dcb`: sha256 `544b3a5ccb92d0863853b7fe1b35b673f5c803454c1489663d651b5e9816e753` (Xbox-fed and MCC-fed equal). | Done, held |
| Models | Same schema reads `mod2` (cyborg: 5 geometries, 19 nodes, equal part counts, 60 positions identical). Rows 68 B uncompressed. | Easy: a vertex reader |
| Bitmaps | 330 shared paths, 461 bitmaps; width, height and mips equal for 382, different for 79 (MCC expands `ay8` to `a8y8` / `a8r8g8b8`). Pixels live in the resource maps. | Medium: resource-map reader plus PC layout decode |
| Sounds | a10: 1,471 snd! vs 1,468; 396 xbox adpcm and 1,075 ogg vorbis inline; sample bytes carry a different wrapper, decode UNVERIFIED. Mouth data equal. | Medium |
| Scripts | Scenario arrays equal except scripts 189 vs 185, globals 85 vs 84, syntax data 655,396 vs 380,076 B. NOT the Xbox script build. | Risk: re-port, do not use |
| Halo 2 | `halo2/h2_maps_win64_dx11` holds 25 MP maps plus mainmenu and shared (26.6 MB), textures.dat 539 MB, sounds dat, all version 13. No campaign maps there (probably in `halo2/preload/paks`, 12.5 GB, UNVERIFIED). `halo2/prebuild/subtitles` exists. h2 readers not tried. | Not started |

## What MCC adds (Scholar)

- The Xbox ISO has no subtitles. MCC adds a subtitle track (about 1,306 EN lines with a speaker prefix) and per-language tables: see MCC_LOCALIZATION_BIN.md, SUBTITLE_BLOB.md.
- Terminals, skulls, achievements: not checked, make no content claim.
- H2 MP stays original in Classic; six H2 maps are remade in Anniversary on a separate engine.
- Lore source of truth: the Xbox script and cutscene docs. No MCC lines in repo docs.

## OpenCE gate (Parity)

- `cache_files.c:884-935` header verify: signatures, file length <= 0x11600000, name terminator, tag data offset and size within TAG_CACHE_SIZE; the custom-edition refusal runs first.
- `cache_files.c:917-921` version gate accepts only 5 (Xbox) and 609 (CE); the gate itself names only those two. That the MCC map is version 13 is Junior's header measurement, not Parity's or OpenCE's: by that reading OpenCE code would refuse an MCC map. Our converters use our own parser, so the gate only matters if OpenCE loads an MCC map.
- `cache_files.c:952-984` build gate keys region and MP on Xbox build strings: an MCC build string needs its own row plus a DEPARTURE row; MP stays off until the tag identity rule passes.
- Tag identity: MP tags must match the Xbox tags index for index. Hash the whole tag block against an Xbox cache before any MP use. A forced header would hide a mismatch, so the hash is the only proof.
- A future MCC asset step must prove its output byte-equals the Xbox output, restore the Xbox files on any stop or error, record hashes only, and carry a DEPARTURE row naming the source and reason.

## Unchecked

`.pck`, `.s3dpak`, `.fsb` contents; classic/remastered switch; bitmap pixels; Ogg decode; scripts; Halo 2 formats; `custom_edition` sounds; campaign BSPs; lightmap bitmaps; normal and tangent decode; collision BSP; shaders; maps other than longest.

## Cost

Host-side only: RAM, VRAM, AICA and disc cost zero. KOS / SH4ZAM path: none (converter code).
