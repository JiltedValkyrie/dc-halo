# Disc load plan (pack map data for fast GD-ROM reads)

Status: research done 2026-10-22 (session dc-halo-47), reviewed by the lead (dc-halo-3d). D0 + D1 coded 2026-10-22 (host tested, KOS built, NOT booted; the speed gain is UNVERIFIED until the user's LOADTIME rows). D2 (load-order sort file) coded 2026-10-22, host tested, NOT booted, same caveat. D3 waits for those rows; D6's dead files can go any time.

## What OpenCE does (source: `<OpenCE checkout>`)

Only four `cache_file_read` call sites read a map at runtime:

| read | where | shape |
|---|---|---|
| tag data | `source/cache/cache_files.c:1227` (`scenario_tags_load`) | ONE blocking read of `header.tag_data_size` (<= 22 MB, models included) to a fixed address, no relocation |
| BSP | `cache_files.c:1378` (`scenario_structure_bsp_load`) | ONE blocking read of the BSP blob per `scenario_switch_structure_bsp` (`source/scenario/scenario.c:1053`); a switch reads nothing else |
| bitmap pixels | `source/cache/xbox_texture_cache.c:844` | lazy, async, LRU texture cache; blocking only from `rasterizer_set_texture_bitmap_data` |
| sound samples | `source/cache/xbox_sound_cache.c:620` | lazy, async, per permutation; music and dialogue are permutation chains read the same way |

- Each Xbox map is self-contained: no shared bitmaps/sounds file (`cache_files_windows.c:1201`; `bitmaps.map` / `sounds.map` are PC Custom Edition, an OpenCE port extension).
- Before a map loads, `game_precache_new_map` (`source/game/game.c:811`) copies the zlib-compressed DVD map to a Z: utility slot in 128 KB sequential blocks (`cache_files_decompress_windows.c:236-256`); all later reads hit Z:, not the DVD.
- `predicted_resources` (`source/cache/predicted_resources.c:37-80`) warms textures/sounds early: camera entering a cluster (`source/camera/observer.c:1206`), held weapon (`first_person_weapons.c:901`), `objects_predict` script.
- Reads are rounded to 512 B (`cache_files_windows.c:895`); no offset alignment in the runtime (the builder does it).
- No dependency walker at runtime: the closure is built offline into the map.

So OpenCE's load is: few large sequential reads, then small lazy reads. The port does the opposite.

## What the port does today (census 2026-10-22, dev CDI parsed)

1. **Every map is already one contiguous block on disc** (mkdcdisc 0.0.4 / libisofs, all weights 0, depth-first walk, names strcmp-sorted). Inside the block the order is alphabetical, not load order: `ANIMS.PAK, AUDIO/ (streams), BITMAPS.PAK, ..., BSP/, CAMPAIGN/, ...`. No `-S` sort file is passed (Makefile:47).
2. **All disc reads go through buffered newlib stdio with a 512 B buffer.** KOS `fs_iso9660.c:1166` sets `st_blksize = 512`; newlib `fread.c` copies a buffered stream one `__srefill` at a time, so each 2 KB sector becomes its own `bdread` single-sector CD command. KOS's multi-sector DMA / CD stream path (`fs_iso9660.c:732-815`) needs a 32 B aligned destination and is never reached through stdio. No `setvbuf` in `src/`. (Confirmed in source; cost not measured.)
3. **Per `level_view`** (load, BSP switch, death, cutscene BSP) the port rereads everything: ~12 files per BSP (`.dcb .dcv .dco .dcn .dlu .dcc .dcl .dyl .dcf .att .pl .dcm`), pak indexes, one seek + read per texture (material order, not offset order), per model, per anim graph, per sfx clip (`level.c load_assets` :1164-1555, sounds :16075-16176). `unload_assets` frees all of it first. Estimated 8-15 MB in hundreds of seek+reads (UNVERIFIED).
4. **The loading screen draws ~2 frames per asset**: `loading.c progress()` (:68-135) on every `loading_show` / `loading_read` (49 call sites in level.c), with a 128 KB text texture memalign + upload each time.
5. **Music streams during the load** (`loading_tick = dialogue_poll`, level.c:17681; music starts before `level_view`), so `audio/music.bin` refills seek away from the map data mid-load.
6. Campaign-start files (map.bin, .dccp, doorcoll/doorfeat, objcoll/objfeat, vehicles, ai.bin, ...) are 220-600 KB in ~15 files per map, outside the LOADTIME clock.
7. Dead files on disc: `sfx/weapon_charge.bin` (never opened), 54 zero-byte `sfx_<bsp>.bin`.

Per map: 61-174 files, 44-105 MB (streams 0-37 MB of that). Largest single whole-file memalign: `.dcb` up to 3.9 MB (d20_muster), `.dcc` up to 915 KB.

## Plan, cheapest first

Each step is a Dreamcast I/O adaptation; none changes gameplay, saves or `package_id`. Each keeps loose files working.

### D0. Measure (needs the user's boot) - coded 2026-10-22

- Extend LOADTIME: one row per phase total for textures, models, anims, sfx clips, tags.pak / hud_sprites, campaign-start files; count CD reads (wrap `fread` / `fs_read` calls: count + bytes). Keep `progress()` time separate from file time.
- Ask the user for a10a -> a10b and a death reload, before and after each step. No gain is claimed without these rows.

### D1. Unbuffered disc reads (likely the biggest win, smallest change) - coded 2026-10-22

- One helper (`src/discio.c`, or in `assets.c`): `disc_open` = `fopen` + `setvbuf(f, NULL, _IONBF, 0)`, or straight `fs_open` / `fs_read`. Large reads go into `memalign(32)` buffers so KOS takes the multi-sector DMA path.
- Switch the whole-file loaders and the pak `read_at` / `loading_read` to it. Small header reads (< 2 KB) stay cheap through KOS's 16-sector cache.
- Risk: code that does many tiny `fread`s on one stream (parsers reading field by field) gets slower unbuffered; those keep a bigger stdio buffer instead (`setvbuf(f, NULL, _IOFBF, 32768)`). Census each call site.

### D0 + D1 as coded (2026-10-22)

- `src/discio.h` / `discio.c`: `disc_fopen` (fopen + `setvbuf(_IONBF)` for read-only modes), `disc_fread` (< 2 KB: plain fread through
  KOS's sector cache; else the head up to the next sector boundary, then the rest straight into a 32 B aligned destination, or through a
  16 KB aligned bounce buffer), `disc_stats` (opens, reads, bytes, bounce fills). Kill switch `DISC_UNBUFFERED` (default 1);
  `-DDISC_UNBUFFERED=0` = plain fopen + fread and loading_read's old 64 KB chunks (counters still count).
- `src/discio_route.h`, the last include of every loader that opens disc files (actor_mover, ai, assets, bipmove, campaign, cinematic,
  collision, dynlight, font, footstep, hud_game, level, loading, map, matfx, objcoll, objlight, scene, vehcoll, weapon): `#define fopen` /
  `fread` to the discio calls. One line per file, no call site edited, so the host harnesses that copy level.c functions keep compiling.
  Not routed (keep stdio): the streams and the sound pipeline (audio.c, credits_play.c, dialogue.c, sfx.c, video.c, aivox.c, ambient.c,
  vehsound.c; dc-halo-4d owns dialogue.c and the sfx streams). `tests/test_discio.py` fails when a new file opens disc files unrouted.
- `loading_read`: 64 KB chunks end on a sector boundary (`64 KB - (offset + done) % 2048`), so every chunk after the first starts on one
  and the CD stream goes on; the destination stays the caller's.
- LOADTIME (level.c `load_phase`): each phase row adds `disc N reads K KB  screen S ms` (discio reads and bytes since the previous row;
  progress() time = loading screen frames + the loading tick's stream refills). Each `load_phase(NULL)` mark prints `disc since the last
  mark` (gameplay's lazy reads at a cleanup; the cleanup + campaign start files at a load). After `files = ...`: `disc this load
  (unbuffered | stdio buffered): opens, reads, KB, bounced, screen ms`. sfx clips, dialogue, music, video are not counted.
- What a boot must show: the same files and bytes (`KB` equal with the switch on and off), lower `bsp dcb`, `models`, `world textures`
  phase ms. If a load gets slower or anything fails to read, build with `-DDISC_UNBUFFERED=0` and compare the two serial logs.
- A/B image (lead builds, never to a tester): in the clean build worktree delete `build/discio.o build/loading.o build/level.o` (the only
  objects that read `DISC_UNBUFFERED`; make does not rebuild on a flag change), then
  `tools/build-game.ps1 -MakeArgs @("disc","EXTRA_CFLAGS=-DDISC_UNBUFFERED=0","CDI_OUT=<out>/halo-dce-dev-stdio.cdi") -SkipProfileBake`, and
  delete the three objects again before the next normal build. Same boot route on both images; compare the LOADTIME rows.
- Risk noted, not measured: an aligned read at a sector boundary makes KOS start a CD stream for the rest of the file; the next seek
  stops it. Per-entry pak reads (textures, models, anims) do start + stop per entry; D5 (offset-ordered, merged reads) removes most of that.

### D2. Load-order sort file (no format change)

**Coded 2026-10-22** (`tools/disc_sort.py`, Makefile `disc`, `tests/test_disc_sort.py`). The generated file is `<CDI_OUT>.sort.txt` next to the image (not in `assets_build/disc`: the staging folder holds only what goes on the disc), made from the folder `DISC_ASSETS` names, so the single dev image and each per-disc folder (`build_map --stage --disc N`) get their own. Kill switch `DISC_SORT=0` (environment or make argument): mkdcdisc's own order, as before. No runtime change, no format change. Checked against the real mkdcdisc 0.0.4 on a small tree: the sorted image lists `LOADING.RGB565, B30/MAP.BIN, B30/BSP/B30A.DCB, B30/BSP/B30A.PL, B30/MODELS.PAK, B30/BITMAPS.PAK, B30/AUDIO/X.BIN, MUSIC.DAT`, the unsorted one `1ST_READ.BIN, B30/AUDIO, B30/BITMAPS.PAK, B30/BSP, B30/MAP.BIN, ...` (alphabetical); no sort-file warnings. `--duplicates-once` is NOT enabled (it changes which copy a file points at; a size question for the per-disc images, not this piece).
Order: `/1ST_READ.BIN`, the root boot files, then per map (src/map.c order): the campaign-start files (map.bin, weapons.bin, bodymesh.bin, tagindex.bin, shield.bin, vehicles.bin, vehpaths.bin, campaign/*), each BSP's files in scenario order (.dcb .dcv .dco .dcn .dlu .dcc .dcl .dyl .dcf .att .pl .dcm), the paks (tags, models + tier paks, bitmaps, anims, hud_sprites, impostors, vehcoll, vehfeat, objcoll, objfeat), sfx/aivox/ambient, any other file, and last the streams (audio/, video/); the root streams (music.dat, gallery_night.dcm) after all maps. Every staged file is listed exactly once (the test, on the real staged disc too); a name with a space is refused (mkdcdisc splits sort lines on white space).
UNVERIFIED: the gain. It follows the D0/D1 caveat (seek time on a real GD-ROM / the emulator's image reader); the LOADTIME rows of a sorted and an unsorted (`DISC_SORT=0`) image of the same build are the A/B.

- Generate `assets_build/disc/sort.txt` at stage time; pass `-S` to mkdcdisc (supported in 0.0.4: `build/mkdcdisc/sort_file.cpp`; higher weight = lower LBA).
- Per map order = port load order: campaign-start files, then per BSP in scenario order (`.dcb .dcv .dco .dcn .dlu .dcc .dcl .dyl .dcf .att .pl .dcm`), then pak indexes (bitmaps, models, anims, tags, hud_sprites, impostors), then sfx, then streams (`audio/`, `video/`) last.
- Disc 1 / disc 2 split unchanged; also try `--duplicates-once` for the 680 MB cap (duplicate `tags.pak` / `sfx_common` across maps).

### D3. Per-BSP pack: one read per BSP (OpenCE `scenario_structure_bsp_load` shape)

- dc-halo-40's earlier proposal: `bsp/<name>.dcx` = small header + the per-BSP files back to back, 2048 B aligned, read with ONE read into one buffer; loaders take pointer + size. Loose-file fallback when no `.dcx`. Staging check fails the build when the pack is stale (pattern of `tools/assets/mover_files.py`).
- RAM: the pack is ~2-5 MB per BSP; the `.dcb` is already one big memalign. Option: the pack's big members (`.dcb`, `.dcc`, `.dcm`) keep their own buffers but are read in one sequential pass (one open, no seeks back), so no single bigger contiguous block than today is needed (fragmentation risk: build 82 "Campaign assets unavailable", PERF_NOTES "Resident retry").

### D4. Per-map level pack (OpenCE `scenario_tags_load` shape)

- `<map>/level.dcx` = the campaign-start files + `tagindex.bin` + `map.bin` + `weapons.bin` + `bodymesh.bin` + `sfx_index.bin`: one sequential read at campaign start.
- Same fallback and staleness check.

### D5. Read the paks in offset order, in one pass

- Build side: order `bitmaps.pak`, `models.pak`, `anims.pak` entries by first use (first BSP's materials, then later BSPs), like OpenCE's builder laying out data per map.
- Runtime: collect the wanted entries, sort by offset, read with one forward pass (merge neighbours into one read when the gap is small) instead of seek + read per entry in material order.

### D6. Load-time hygiene (not packing, but the census says it costs)

- `progress()`: redraw at most every 200 ms, not per call; no text-texture memalign per call.
- Pause music refills during `load_assets` (or pre-fill), so the drive does not seek to `music.bin` mid-load. OpenCE plays music from the Z: copy, not the DVD, so this is a DC constraint.
- Drop the dead files from staging: done 2026-10-22 (`build_map.disc_sfx_files`, both stagers): the 54 empty group paks and the ten
  `weapon_charge.bin` (138 KB, copied into `sfx_play.bin` by `sfx_areas.py`) stay on the PC; staging fails if an empty pak still has an
  index entry. Every other staged file is opened by `src/` (census 2026-10-22).

### CD-R fit (2026-10-26): both release discs under an 80-minute CD-R

Her decision: each disc of the two-disc split (`tools/stage_discs.py`, the launcher's GD-ROM mode) burns to an 80-minute CD-R, with 3 % free.
The single image (Emulator, GDemu: `assets_build/disc`) is not split and keeps every file.

**How it is counted.** `stage_discs.disc_sectors` copies mkdcdisc's own count (`third_party/mkdcdisc`: `disc_layout.hpp` CD_80MIN_SECTORS = 360,000,
`disc_image.c cd_session_length_in_sectors`). The default Audio/Data layout has:
- session 1: lead-in 4500 + lead-out 6750 + pregap 150 + the 4 s silence track 300 = 11,700 sectors;
- session 2: lead-in 4500 + lead-out 2250 + pregap 150 + postgap 2 = 6,902 sectors, plus the ISO;
- the ISO: every file rounded up to 2048 B, plus 1ST_READ.BIN (the ELF's loaded span, about 1.6 MB), plus a rounded-up model of the ISO 9660 / Rock Ridge records;
- a disc under 74 minutes is padded up to about 335,000 sectors (`estimate_padding_sectors`). That padding is filler, not content.

So 36 MiB of every disc is session overhead, before any file.

**Checked against halo-dce-v0.3.8-b2.cdi** (1,317,448,905 B, 1155 files + boot). The CDI holds 2352 B per audio sector and 2336 B per data sector, and the
lead-ins and lead-outs are not stored. That gives 581,973 sectors. The model, run on the same file list with today's sizes, gives 582,021: +48 sectors, 0.01 %.
Some tags.pak files changed after b2, so the error cannot be split between the two.
`python tools/stage_discs.py --sizes` prints the sizes from a staged folder without copying. `stage()` prints the same numbers for the folders it wrote,
and stops with an error when a disc is past 360,000. `tests/test_disc_cdr_fit.py` pins the model, the placement, and plan == stage. Where
`assets_build/disc` exists, it also checks both discs against 349,200.

**What goes where** (`stage_discs.ROOT_ONE_DISC`). The maps never move: a10 a30 a50 b30 b40 = disc 1, c10 c20 c40 d20 d40 = disc 2, as before.
- Both discs: the menu's boot files (logo, fonts, scene, the click pcms, music.dat), gallery.pak + gallery_shadow_proxy.pak (level.c reads gallery.pak outside the viewer too:
  SETTINGS > MASTER CHIEF = HALO 2, the OUTPOST / FIREFIGHT bodies), gallery_h2sky.bin, credits_art.pak.
- Disc 1 only: gallery_night.dcm. It is UNDER COVER OF NIGHT, the song of most OUTPOST pages, and OUTPOST's first contracts are on disc 1 maps.
- Disc 2 only: gallery_opening / long / ending / h2theme.dcm, credits.dcm, dce_*.dcm (the DISCOGRAPHY songs, whatever their number).
- The DISCOGRAPHY arena copies inside the FIREFIGHT hosts (b30, c40 / ffc40, d40 `audio/`) stay: they are FIREFIGHT arena music, and part of the map's sound files.

| sectors (MiB) | before | after | free of 360,000 |
|---|---|---|---|
| disc 1 (+ ffc40) | 450,177 (879.3) | 335,339 (655.0); 328,090 before the 74-minute padding | 6.9 % |
| disc 2 | 363,829 (710.6) | 344,611 (673.1) | 4.3 % |
| single image | 590,417 (1153.2) | unchanged | GDemu / emulator only |

Before the change neither disc burns.
Disc 2 cannot shed 3 % with the songs alone. Disc 1 has room for one song only once credits.dcm (29.5 MB) leaves it. That is why the credits music is on disc 2.

**What the player sees on disc 1.** Every reader probes the file, so there is no prompt and no code change. `tests/test_disc_cdr_fit.py` fails if a new reader of a one-disc file appears.
- MORE > MUSIC and the viewer list TITLE THEME and UNDER COVER OF NIGHT (`audio.c` track_present).
- DISCOGRAPHY: the HALO album shows those two, and DC EVOLVED is hidden (`main.c` dg_present, `discog_player.h` dp_list_rows).
- OUTPOST pages whose song is missing play the title theme (`outpost_music.h`).
- The OUTPOST opening plays without the Halo 2 theme (`outpost_intro.h`). That theme is not on a disc without her Halo 2 disc anyway.
- The menu's CREDITS roll has its pictures but no music (`level.c credits_music_path`, `credits_play.c`). The roll after d40 is on disc 2, which has the music.

On disc 2, the OUTPOST pages that use UNDER COVER OF NIGHT play the title theme instead.

**Open.** Disc 2 has about 4,600 sectors (9 MiB) to spare before the 3 % line, and 15,400 (30 MiB) before the CD-R limit. The four DISCOGRAPHY songs that
replace today's three (76 MiB) must stay under about 85 MiB together, or a song moves to disc 1 (about 21,000 sectors free there). Another option is a lower
`tools/import-discography.py --rate`, which is her call.

**Her OUTPOST songs (2026-10-27).** Svet Sinteze and AnniH8tion left (26,804 sectors on disc 2); her four songs came at 22050 Hz (`tools/assets/outpost_music.py`,
docs/archive/audio/AUDIO.md "OUTPOST songs and FIREFIGHT's fight music"): A ROOM WITH A DOOR and THE LONG WATCH on both discs, the two fight songs on disc 2, and the fight copies in
one `ffmusic/` folder per disc instead of 9,975,072 bytes in each host map. Measured with `stage_discs.plan` on the staged folder of 2026-10-27 (story_art.pak not in it):
disc 1 335,336 -> 341,886 sectors, disc 2 345,914 -> 344,570 (limit 349,200). At 32000 Hz the four would not fit disc 2.

### Out of scope here, flagged for the lead

- A BSP switch and a death reload everything (`unload_assets`); OpenCE's switch reads only the BSP blob and keeps textures/sounds cached (LRU). Keeping textures/models/sfx resident across a switch is the real OpenCE-shaped fix but touches VRAM/RAM budgets and resident retry; its own plan.
- No async I/O: OpenCE has an I/O thread; KOS could stream in a thread, but D1-D5 first.

## Files touched (for coordination)

D1: loaders across `src/` (level.c, assets.c, collision.c, objcoll.c, campaign.c, sfx.c, ...). D2: `Makefile`, `tools/assets/build_map.py` / `build_a10.py` (sort file). D3/D4: `tools/assets/build_map.py`, a new pack writer + staleness check, `level.c map_file()` and the loaders, tests that pin staging (`test_maps`, mover_files). D5: `tools/assets` pak writers, `level.c` texture/model/anim loaders. All through the lead.
