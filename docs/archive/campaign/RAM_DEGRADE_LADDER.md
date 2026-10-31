# RAM degrade ladder: tight maps shed OUR additions, never gameplay

Status: **design only, 2026-10-24, HEAD 3bbe7b8. Nothing coded, built or booted.** Written for the Ghost enable
([vehicles/GHOST_DESIGN.md](../feature/GHOST_DESIGN.md) G5) but it holds for any later vehicle or script work that costs main RAM on a map.
Ruling (Emerald May, relayed 2026-10-24): "We need 1:1 gameplay, so if the space is tight, downsample the upsampled things we added. ... It doesn't have to be all or nothing."
So **no map is left without its vehicles; a tight BSP gives back things the port added, step by step, only as far as needed, and only on that BSP's map.**

## 1. Which pool is tight (the lead's check, confirmed with numbers)

| Pool | Limit | Tight on | Evidence (today, built files) |
|---|---|---|---|
| **Main RAM** (`campaign_floor.py`, 11 MiB floor) | 11.0 MiB | **c40_b 29,376 B spare, d20_hangar 64,348 B, b40_a 175,972 B** | `python tools/assets/campaign_floor.py c40 d20 b40` |
| AICA sound RAM | 1792 KB per BSP (1728 on a10 / a30) | none of the three | worst BSP ambience 304 KB (b40_c, c40_c), 189 KB (d20_exterior); the worst weapon set 471 KB and HUD tags 66 KB are the other counted blocks, so about 0.85-0.9 MB of 1792 KB; a map's vehicle loops add 166-198 KB (a30) and the Ghost loop about 15 KB. `sfx_areas.py` already gates it per BSP and drops sfx quality steps by itself (`sfx_quality.json`) |
| Disc | per disc | not checked here | dialogue 22050 Hz c40 `dialog.bin` 4.5 MB |
| VRAM | 8 MB | **not measured on the host** | Ghost textures 46,424 B; the numbers come from VERBOSE TEX rows on a boot |

**Dialogue and music do not touch main RAM.** They stream through fixed 16 KB rings (`dialogue.c CHANNEL_BYTES`), so their rate costs disc size and ring margin
only. Dialogue is **22050 Hz at HEAD, the retail rate** (`docs/archive/audio/AUDIO.md` "Audio quality": the port stored 11025 before e194d43; it is not an upsample but a restore),
music 22050 Hz, cutscene 44100 Hz mono (a downmix of retail stereo), title music 44100 Hz. A 33% cut (22050 -> 14,700 Hz) on a tight map frees **0 B of main RAM and 0 B of AICA RAM**;
it frees about 1.5 MB of c40's 4.5 MB `dialog.bin` on the disc and widens the ring half from 0.74 s to 1.1 s (ADPCM 11 -> 7.4 KB/s; the real-hardware crackle report in
`docs/archive/audio/AUDIO.md` "Real hardware: stream margins" is the same ring). So audio steps stay in the ladder **for disc and ring margin**, not for this problem. SFX downsampling frees AICA
only, which nobody is short of here; the existing per-BSP gate already steps clip rates down when a BSP does not fit.

## 2. What a vehicle enable costs on main RAM (the floor already holds the models)

`campaign_floor.py` takes every model from the BSP's `.pl`, the vehicle models included (checked: Ghost, Banshee, dropship... tags are inside the three floors). What enabling a map adds:

| Item | c40_b | d20_hangar | b40_a | How known |
|---|---:|---:|---:|---|
| `vehicles.bin` (about 2.5 KB a type + 1.5 KB: a30 6 types 16,212 B, b30 7 types 17,096 B, d40 11 types 28,156 B) | about 16 KB (palette 6) | about 10 KB (3-4 types) | about 24 KB (palette 9) | estimate, +-4 KB |
| code + DCVS rows + `hover_level` (live + checkpoint 288 B) | about 3.3 KB | same | same | estimate |
| ship hulls `vehcoll.pak` + `vehfeat.pak` + decode cache 18.6 KB (a50 44 KB, d40 38 KB, a30 53 KB) | about 40 KB (Banshees) | about 40 KB (dropship + Banshee) | about 50 KB (Banshee, dropship, Pelican) | estimate by the closest built map |
| **Total** | **about 60 KB** | **about 53 KB** | **about 77 KB** | |
| Headroom today | 29,376 B | 64,348 B | 175,972 B | measured |
| After enable | **-31 KB (does not fit)** | +11 KB | +99 KB | |
| Rule for a tight BSP: headroom must stay >= enable cost + **64 KB** (the lead's margin; the 576 KiB `AMOVE_RAM_RESERVE` is the runtime margin, not counted) | needs 124 KB, short **95 KB** | needs 117 KB, short **53 KB** | needs 141 KB, **ok (+35 KB)** | |

G5 step 0 replaces these estimates with measured bytes: run `export_vehicles` and the hull baker for the map into a scratch folder (no staging), read `vehicles.bin`, `vehcoll.pak`, `vehfeat.pak`.

## 3. The ladder (main RAM only; each step only as far as needed, in this order)

**CORRECTION 2026-10-24 (found from the a30 Warthog bug, 06db5b1): the Chief's body is NOT a ladder step on any map with vehicles.** `player_body` (the cyborg model + the player's graph) is the death body
AND the seated driver: `level.c sync_vehicle_placements` builds the seated Chief placement from it (`c->model = player_body; c->seated = 1`) and `vehicle_seats_setup` reads the seat idle / enter / exit clips from
its graph; `player_body < 0` means **no Chief is drawn in the seat**. It is optional only on a map with no `vehicles.bin` (a10, c10, c20 today). `src/ram_policy.h` encodes it: a vehicle map reserves the
render buffers only. The first draft of this table had the body as L3 (1,033,136 B); it is gone.

| Step | What it drops (all are port additions or optional) | Frees, per BSP (today) | Player-visible loss | In code |
|---|---|---|---|---|
| **L0 lean body graph (not a degrade)** | the clips of the body graph the port never plays (see the next section). The body plays the map's vehicle-seat clips, the death / ping clips, the idles and the cryo tube's pair | **383-560 KB on every campaign map but a10** (measured, table below) | **none**: the same clips, byte for byte | **yes: `convert_anims.py body_keep`, rebuild pending** |
| **L1 shadow proxy rows** | `shadow_proxy.pak` rows of the BSP's characters. Already taken at run time only when the reserve stays free (`level.c shadow_proxy_attach`), only for OBJECT SHADOWS WORLD SERIES / CALIBUR, and AFTER the body: they never compete with it | c40_b 18,620 B, d20_hangar 15,960 B, b40_a 15,960 B (floor counts the worst case) | WORLD SERIES / CALIBUR character shadows fall back to the plain box when the heap is short (today's rule) | runtime: yes; by data: no (a step is added when a map needs it gone) |
| **L2 character tier cap** | the heaviest character tier blobs (`models_b.pak` Balanced, `models_f.pak` Fidelity / Xtreme; `models.pak` is Performance): characters of this map load at most the base tier | up to c40_b 40,224 B, d20_hangar 15,136 B, b40_a 68,320 B | OBJECT DETAIL Balanced and up show Performance characters on this map | **yes, enemies only, Balanced only: `level.c RAM_L2_MAPS` (a30, her pick 2026-10-27), `model_row` takes the models.pak blob; b30 outside waits for its numbers** |
| **L4 object light grid** | `bsp/<name>.dcl` (`level.c`: optional, objects get `default_object_lighting`); loaded BEFORE the body, so it feeds the body | c40_b 166,582 B, d20_hangar 124,988 B, b40_a 215,312 B, **a30_a 121,926 B, a30_b 196,360 B** | scenery, vehicles and characters lose the baked room lighting on this map (depth-cues feature) | **yes: `ram_ladder.json` step `light_grid` (a30_a, a30_b now)** |
| **L5 audio, disc and ring only** | dialogue 22050 -> 14,700 Hz on this map (33%); cutscene / music rates | 0 main RAM, 0 AICA; disc about 1.5 MB (c40), wider ring margin | dialogue is slightly duller; also helps the real-hardware crackle | no |
| **L6 SFX class rates, AICA only** | `sfx_quality.json` steps down (A 16538 Hz -> B 11025 Hz) | AICA only | none of these maps needs it; the existing gate does it by itself | gate exists |
| **L7 VRAM** | 256 px / hero-quality textures added by the port, the texture cap | unknown until a TEX row from a boot | only if a boot shows VRAM tight with vehicles on | no |

**L3 (removed):** the player body, only on a map WITHOUT vehicles (`vehicles.bin` absent): 1,033,136 B (model 56,656 + graph 778,168 + DCDA 8,440 + DCWC 268). Kept as a possible step for a10 / c10 / c20 only
(the loader already falls back to the camera-only dead camera). Not for a30, b30, b40, c40, d20 (the last three become vehicle maps by the Ghost / vehicle enable).

### L0, the lean body graph: coded 2026-10-24 (`convert_anims.py body_keep`), measured, rebuild pending

The body graph of every campaign map but a10 is baked lean (`BODY_TRIM_MAPS`). What it keeps, as antr clips (`tests/test_body_graph_trim.py` compares every kept clip with the whole graph byte for byte):
- the clips of the unit seats the **map's own vehicle palette** names (a map's seat labels are read from the scenario whether or not `VEHICLES` is on, so b40 / c40 / d20 keep the Ghost's `G-driver`, the Scorpion's, the turret's clips today and need no re-bake when they turn vehicles on), plus the cryo tube's `CT-driver exit` / `idle`;
- the unit damage table's death and ping clips (every populated entry, 132 of 176 on the cyborg, every section and direction) with their permutation chains, and the stand seat's airborne / landing death clips;
- the idles: the `DCWC` stance rows' idle and the default idle (`anim_find_idle`), permutations included (what `m->idle` and `stance_idle` point at: the pose the death blends from and a placed Chief stands in); the mouth clip; the `next` closure of all of it.
Dropped: the walk / airborne / crouch / turn / fire / melee clips of weapon stances. Nothing walks or fires with this graph: **no spawn names the cyborg model on any of the ten maps** (tested on every built map from `runtime_audit.json`), the converter refuses to trim a graph an AI actor's biped uses, and the gallery's Master Chief comes from a10, which stays whole. `--body-trim-safe` keeps the stance family too (about 100 KB more per map) and `--no-body-trim` the whole graph, for a boot that shows a problem. Every table of the graph (`DCDA`, `DCWC`, `DCMA`, `DCVS`, `DCFA`) is indexed through the lean clip set, so a dropped clip reads -1 exactly as an unusable one did.

Measured by baking each map into a scratch copy (the whole-graph bake of every map is byte-identical to today's `anims.pak`; the lean one is the pak that `build_map.py --map <m> --only anims` writes). `campaign_floor.py`, headroom to 11.0 MiB, before -> after, with the light grid on a30 back and the same enable costs as above:

| BSP | headroom today | with the lean graph | cyborg graph |
|---|---:|---:|---|
| a30_a / a30_b | 1,275,898 / 1,222,664 | 1,731,794 / 1,678,560 | 760 -> 317 KB (63 of 195 clips) |
| **c40_b** | **29,376** | **471,316** | 760 -> 330 KB (71 clips) |
| **d20_hangar** | **64,348** | **571,880** | 760 -> 267 KB (46 clips) |
| **b40_a** | **175,972** | **559,028** | 760 -> 388 KB (86 clips) |
| b30a | 657,294 | 1,098,378 | 331 KB |
| a50 muster / hangar / control | 553,578 / 652,606 / 630,434 | 1,063,770 / 1,162,798 / 1,140,626 | 264 KB |
| c10 interiord | 1,560,510 | 2,070,702 | 264 KB |
| c20 2 / 3 | 2,095,068 / 1,983,720 | 2,655,252 / 2,543,904 | 216 KB |
| d20 muster | 515,762 | 1,023,294 | 267 KB |
| d40 b / c..h | 507,646 / 0.97-2.0 MB | 938,974 / 1.4-2.4 MB | 341 KB |
| c40_a | 710,322 | 1,152,262 | 330 KB |

Every tight BSP gains 383-560 KB. The enable costs estimated above (60 / 53 / 77 KB) plus the 64 KB margin (124 / 117 / 141 KB) fit c40_b, d20_hangar and b40_a **without a single degrade step**, and a30 keeps its light grid. The ladder machinery (`ram_ladder.json`) stays, empty, for the next map that needs it.
Rebuild (per map, anims only, not the whole map): `python tools/assets/build_map.py --map <m> --only anims` for a30, a50, b30, b40, c10, c20, c40, d20, d40 (a10 is not touched), then restage the discs.

### Numbers for the three maps with the Ghost (and every other vehicle of the map) enabled, WITHOUT L0 (the fallback if the lean graph is ever refused) and without the body step

| BSP | Shortfall (margin rule) | Steps | Freed | After |
|---|---:|---|---:|---|
| **b40_a** | none (+35 KB over the margin) | none | 0 | headroom about 99 KB |
| **d20_hangar** | 53 KB | L1 16.0 + L2 15.1 = 31.1 KB: 22 KB short, so **L4** (125.0 KB) | 156,084 B (L1 + L2 + L4) | about 103 KB over the margin |
| **c40_b** | 95 KB | L1 18.6 + L2 40.2 = 58.8 KB: 36 KB short, so **L4** (166.6 KB) | 225,426 B (L1 + L2 + L4) | about 130 KB over the margin |

Without the 64 KB margin rule: c40_b needs 31 KB, covered by L1 + L2 alone; d20_hangar and b40_a need none. **Every step taken (L1, L2, L4) frees 225 KB on c40_b, 156 KB on d20_hangar, 300 KB on b40_a;
L0 adds about 0.5 MB to each.** All three fit, so **no gameplay item has to give for RAM**, but without L0 the light grid (L4) is the only big visible step left on c40_b and d20_hangar: that is the reason L0 comes first.
Caveats: (1) the floor is not a measured peak and a30's real floor undercounts by more than 1.2 MB (the game failed at the cyborg stage in Flycast), so every number here is a floor, not a promise; (2) enable
costs are estimates until G5 step 0; (3) the floor counts the heaviest OBJECT DETAIL tier and shadow setting; (4) VRAM is not measured; (5) a50, c10, c20, d40, b30 are not summed here.

## 4. Where the ladder lives: data, not code

- **`tools/assets/ram_ladder.json`** (one file, per map, per BSP): `{"version": 1, "maps": {"a30": {"a30_a": ["light_grid"], "a30_b": ["light_grid"]}}}` (the first entries, coded in `83_a30_body`). The steps are the names above (`shadow_proxy`, `tier_cap:<base|balanced>`,
  `light_grid`, `dialogue_rate:14700`, `sfx_rate_cap`, `texture_cap`; **there is no `death_body` step: the body is the seated driver on a vehicle map**). Only `light_grid` has code today
  (`tools/assets/ram_ladder.py`: an unknown name is refused). An absent BSP degrades nothing.
- **Converters read it.** `build_map.py` passes the BSP's step list to the pieces that already write the files: `shadow_proxy.py` omits the rows, `export_object_lights.py` writes no `.dcl`,
  `convert_models.py` writes no tier blob rows for that BSP's characters beyond the cap, `convert_audio.py` takes the dialogue rate for that map's `dialog.bin`.
- **The runtime reads a flag word, not a rule.** Steps that are a runtime choice (the tier clamp; the body is never one on a vehicle map) go in one `u16` per BSP in the BSP's existing header (or `<map>.dccp`; the
  format change is a field added at an unused tail, `SAVE_VERSION` stays). `level.c player_body_load` and the tier selection test the bit. No map name appears in `src/`.
- **`campaign_floor.py` verifies it.** It subtracts each listed step's bytes from the floor, adds the map's measured `vehicles.bin` / hull bytes, and fails the build when a BSP's headroom is
  below the margin; it also fails when a step is listed that frees 0 B (stale manifest) or a tight BSP lists nothing. Test: `tests/test_ram_ladder.py`, plus the existing `FLOOR_CEILING` pin.
- **A tight map degrades by editing the manifest**, and the staging log prints "c40_b: shadow_proxy, tier_cap:base (freed 58,844 B)" so a tester knows which of our additions it lost.

## 5. Open questions for Emerald May

1. ~~Body graph trim~~ and ~~a30 light grid~~: settled 2026-10-24 (the lead: the trim is lossless; the a30 light-grid lines are removed in the same patch).
3. Is **Performance-tier characters on c40_b / d20_hangar when she picked Balanced or higher** acceptable (L2), if L0 is not enough?
4. **Keep the 64 KB margin rule** for tight maps? Without it c40_b needs only L1 + L2 and d20_hangar nothing.
5. Dialogue 33% cut (L5) only if the disc, not RAM, runs short?

## 6. Boot rows: what one a30 boot must print (coded, `83_a30_body`)

- `LOADRAM <free> KB free, arena free <KB> KB, <stage>: <asset>`: one row per loading stage (the stage text changes), the free RAM when it starts. The last row before a failure is where the heap ran out.
- RAM diet D0: `LOADRAM ... | largest <KB> KB, arena <KB> KB, ordblks <n>, keepcost <KB> KB` and the same tail on `HEAP after load`; `HEAPFRAG menu buffers|load failed|vmu save: free <KB> KB, largest ...` rows. `largest` is the biggest single malloc that fits now (a bounded malloc/free search, `src/heap_probe.h`: mallinfo cannot say it); `ordblks` the free chunk count (many = fragmented), `keepcost` the top chunk. `largest` far below `free` means the heap is in pieces: the sfx block read (128 KB), the .dcm mover and the render buffers each need one piece.
- `Player body: RAM <free> KB free, needs <body> KB + <reserve> KB reserve (render buffers <KB> KB), vehicle|no vehicles map`: every load. On a vehicle map the reserve is the render buffers only.
- `Player body unavailable (RAM ...): VEHICLE MAP: the seated Chief will not be drawn, add a ladder step for this BSP`: only if the heap cannot hold the body and the render buffers at all.
- `ram ladder: <map>/<bsp>: <file> not staged (<n> B of main RAM kept free)`: the staging log, so a tester knows which of our additions a BSP lost.

## 2026-10-25 her a30_a boot: "Out of RAM: render buffers 11 K..." (47, read-only audit, nothing booted)

- **What it is.** `level.c load_assets` allocates the five render buffers (`xf`, `xf_out`, `xf_argb`, `xf_scr`, `chunk_order`) last. The title text was `Level a30_a failed: Out of RAM: render buffers 11 KB free, <n> KB needed` (stage `Out of RAM: render buffers`, asset `<free> KB free, <need> KB needed`, `render_buffer_bytes()`); the footer cut it at 11 K because the one line beside the version is about 300 px wide. Fixed in `menu_draw.c footer`: an error that does not fit that line wraps over the full width, never cut (`tests/load_error_popup_test.c`).
- **Why it can happen on a vehicle map.** `ram_policy.h` gives a vehicle map a reserve of the render buffers and nothing else, checked when the body loads (`player_body_load`). Everything allocated AFTER that check (`ff_bodies_load`, `vehicle_seats_setup`, `vehicle_rider_rows_setup`, `shadow_proxy_attach_all`, the texture/card/env-probe work of `load_assets`) comes out of those same bytes, so the buffers can be refused even though the body check passed. Free RAM at the failure was 11 KB.
- **What changed since 37f61ba (the boot's source), by the SH-4 link (kos-cc, the game's flags), image end address:** 37f61ba 0x8c48d984; HEAD 661f45a 0x8c491364 (+14,816 B: .text +9,088, .rodata +2,404, .bss +4,224, .data +8); HEAD + sh4dow_packed_only + foggy_hill_cone_tiers + aim_linetrace 0x8c491584 (+544 B more; its .bss +10.9 KB is repaid by .text -6.1 KB and .rodata -2.1 KB). `kos_debug.patch` (-DNDEBUG -DDBGLOG_DISABLED in KOS) and `menu_triggers.patch` (does not apply to HEAD's level.c; text only) were not measured; the first shrinks the image. The heap above the image is 11,988,124 B at HEAD (0x8d000000 minus the image end). No campaign path of `load_assets` changed between the two commits (the 353 `level.c` lines are FIREFIGHT, VMU, rumble and menu code), so the failure is NOT fixed in HEAD: HEAD has 14.8 KB less heap than the failing build.
- **What the floor says.** `campaign_floor.py` puts a30_a at 9.48 MiB (1,594,134 B under the 11.0 MiB budget). That cannot produce 11 KB free: the heap is 11.43 MiB, so the load used about 2 MB the floor does not count (or her disc's `a30` files are not the files `assets_build/a30` holds now). The floor is a model of the files, not of the heap. The next boot's serial log decides it: the `Player body: RAM n KB free ...` line and the `LOADRAM` rows from `Loading player body` to the failure give the consumer.

## Chief 2 maps capped at 256 px (her rule 2026-10-25)
The game-loaded Halo 2 Chief (ALT BODY row, h2_chief.alt_item play mode, and the Mark VI F body on his mesh) holds no map above 256 px, no 512 twin, no detail
layer (metal_dirty, 43,696 B raw 565 with mips) and no bump. Left: base 256 VQ (23,894 B), armour + visor sphere maps 128 px (2 x 43,696 B), black 8 px, the 8
swatch copies 256 VQ (FIREFIGHT). Saved per load: 43,696 B (detail: pak read, RAM copy, VRAM when drawn) in the campaign and FIREFIGHT; 89,430 B per map in
the pak and in FIREFIGHT's RAM/VRAM (the campaign already skipped the twin at runtime, 6e16402). The viewer row (alt_item viewer=True) keeps 512 + detail. Rebake: gallery.pak.

## F1-F4: the menu and credits buffers leave the image .bss (2026-10-26, coded in the copy, not booted)

**Why.** Four static arrays that only the menu or the credits use sat in the image `.bss`, so EVERY campaign BSP, FIREFIGHT host and cutscene started with a heap 1,310,720 B smaller (`ramladder_notes2/auditA.md` T7-T10, symbols read from the linked ELF with `sh-elf-nm -S`). The orders: each buffer exists only while its screen is up (taken on entry, freed on exit), one hard `release_menu_buffers()` at the start of every load path, no resident chunk for the credits. OpenCE precedent for the ordering: `main_setup_connection` disposes the UI map before `main_new_map`; this is port memory management, not a gameplay change.

| Row | Buffer | Bytes | Measured source | Now |
|---|---|---:|---|---|
| F1 | `scene.c` `upload[1024*512]` (menu frame staging) | 1,048,576 | `_upload` 0x100000 in the ELF symbols (auditA T7); `scene.o` `.bss` 1,051,684 -> 3,108 | no buffer at all: the frame goes to the 1024 x 512 VRAM texture row by row (`pvr_txr_load`, 480 rows of 1,280 B); the margin the old buffer sent as zeros is cleared once by `pvr_sq_set32` when the texture is taken |
| F2 | `credits_play.c` `pcm[64K]` int16 (credits music fill) | 131,072 | `_pcm`; `credits_play.o` `.bss` 131,124 -> 60 | `mb_slot_t pcm_slot`, `memalign(32)` in `music_start`, freed in `music_stop` (size kept: the stream asks for at most 64 KB, the old array was twice that) |
| F3 | `credits_art_load.c` `chunk[64K]` (picture staging) + `head[1296]` | 65,536 + 1,296 | `_chunk`; `credits_art_load.o` `.bss` 68,400 -> 1,576 | `chunk_slot`, `memalign(32)` in `credits_art_open`, freed in `credits_art_close`; `head` is a stack local |
| F4 | `audio.c` `samples[64K]` (title music AICA fill) | 65,536 | `_samples`; `audio.o` `.bss` 65,734 -> 206 | `samples_slot`, `memalign(32)` in `audio_init`, freed in `audio_shutdown`, `drop_music` and `audio_release_buffers` |
| | **Sum (objects)** | **1,311,992** | the four `.o` files, compiled with the game's flags before and after | |
| | **Image** | | `sh-elf-size` of the linked `halo-dce.elf`, HEAD 9c68880 against this copy (same flags, no git stamp) | `.bss` 3,057,028 -> 1,744,980 B (-1,312,048 B; `.text` +1,024 B); the image end moves down by that and the heap at a level start grows by it. `sh-elf-nm -S`: HEAD has `_upload` 0x100000, `_pcm` 0x20000, `_samples` 0x10000, `_chunk` 0x10000; this copy has none of the four, only three 8-byte slots (`_samples_slot`, `_pcm_slot`, `_chunk_slot`) |

**`release_menu_buffers()`** (`level.c`, declared in `level.h`, owners listed in a table, pure helper `src/menu_buffers.h`, host test `tests/menu_buffers_test.c`). It frees the audio fill buffer (unless a live stream still reads it: the viewer and the OUTPOST opening keep the title music's stream through their loads, so they keep its 64 KB) and the credits buffers, then prints `HEAP menu buffers: free before N KB, after M KB (released B B)` with the same `sys_free_ram()` as the `LOADRAM` rows. Idempotent: a second call finds every slot NULL. Called FIRST in `level_view`, `level_campaign`, `level_firefight`, `level_outpost_range`, `level_gallery`, `level_credits`, `level_outpost_intro`, `level_outpost_reader_doc`, `level_outpost_reader`, and by `main.c`'s launch after the menu is torn down (its row is the free RAM a level starts from). `tests/test_menu_buffers.py` pins that list from the source (a new public loader that does not release first fails the test), the NULL checks (`fill` in audio and credits, `read_chunk`, `scene_render`), and that `level.c` never touches the slots.

**F1 peak comparison (menu running, no level resident).** Static (before) 1,048,576 B of `.bss` in every level; allocate-on-entry 1,048,576 B of heap while the menu is up, one contiguous block the menu return has to find after `title_buffers_init` (2 x 614,400 B), a new way for `scene_init` to fail; per-row upload 0 B of heap and 0 B of `.bss`, 614,400 B of store-queue traffic per changed frame instead of a 614,400 B `memcpy` plus a 1,048,576 B copy. The per-row path has the lowest peak, so it stays and there is nothing for F1 to allocate or release. Risk for the boot: 480 `sq_cpy` calls per changed frame (only when the menu page changes: `ui_hold`); the title logo/scene frame rate is the thing to look at, and the bilinear edge at the right and bottom of the frame (cleared margin).

**Allocation failure on entry never crashes.** Audio: `audio_init` prints `AUDIO: no main RAM ...` and takes the `invalid` path (no menu music, `audio_music_ready()` 0, main.c retries as before). Credits: no buffer for the music = a silent roll (`CREDITS: no main RAM for the 128 KB music buffer`), no chunk = no carousel, the drawn background (`CREDITS ART: no main RAM for the 64 KB staging chunk`), exactly as a missing file.

**What the credits need at the start and while playing, and the load time.** At the start (`credits_art_open`, before the roll clock and the music start): the 1,296 B header, then pictures 0 and 1 read completely (`credits_art_load_now`): 67,584 + 133,120 = 200,704 B (`credits_art.pak` is 2,984,768 B, 20 pictures, biggest 524,288 B raw). While playing: the next picture only, one 64 KB chunk a frame with a 120 ms gap (a VQ 133,120 B picture = 3 chunks, a raw 524,288 B one = 8), through the one 64 KB chunk. A full-pack read at the start (2.98 MB) would be about 2 s of visible hitch and would not fit two 524,288 B VRAM slots, so the pictures stay streamed; the chunk is the minimum staging a store-queue copy needs (VRAM cannot be a `fread` target), and it is freed with the roll. The music buffer is 128 KB for the roll.
Estimate (ASSUMPTION, GD-ROM at 12x CAV through KOS `fread`: about 1.5 MB/s sustained, 120 ms for a seek; the first boot's `CREDITS ART: picture ...` rows give the real numbers): start = header seek 120 ms + 200,704 B / 1.5 MB/s = 134 ms + SQ copy to VRAM 2 ms, about 0.26 s before the first frame, music prefill after it about 0.1 s; the two `memalign` calls add microseconds. Nothing is added to the disc traffic: the same reads as before, so no new hitch. Mid-roll, one 64 KB chunk is about 44 ms of read (a frame of that length is what `CREDITS: second N worst frame` logs). Peak heap of the roll: 131,072 + 65,536 = 196,608 B, with no level resident.

**Not reachable from a level (source pins, `test_dead_buffers_are_not_reachable_from_a_level`).** `scene_render`/`scene_init` are called only from `main.c` (`scene_render` main.c:203 wide test and main.c:368 menu loop); the credits slots are used only inside `credits_roll`, whose two callers are `level_credits` and `campaign_credits` (the roll takes and frees its own buffers; the level is unloaded by then); `level.c` reaches the audio stream only through `audio_poll()` (level.c:23785 the viewer frame, level.c:25983 `gallery_music_tick`), which returns at once when no stream is alive, and `fill` NULL-checks the slot. The credits roll's two callers are level.c:24715 (`level_credits`) and level.c:24704 (`campaign_credits`).

**Boot rows to read.** `HEAP menu buffers: free before N KB, after M KB (released B B)` at every launch and every level entry (the second is `released 0`); `CREDITS ART: ...` and `CREDITS: music ... worst read` as before; the menu's frame rate and the frame's right/bottom edge.

## Detail pool retry guard and HEAP rows

`detail_store()` (level.c) takes the 131,072 B detail pool lazily. A failed malloc used to be retried on every chunk of every frame. `alloc_guard.h` holds the failed request and the
free RAM at the failure; the retry waits until free RAM has grown by at least the request (looked at once a frame). `unload_bsp` resets it at every level load. The serial log
gets `DETAIL store failed N` on a failure, the VERBOSE page the same counter, and `HEAP after load: free N KB` once the level is loaded (next to the `HEAP menu buffers` row
every load path prints). F1 is the 1,048,576 B menu upload buffer, memalign'd in `scene_init` and freed in `scene_shutdown`.

## 2026-10-27 her a30 / b30 Balanced out-of-memory picks (coded, nothing booted)

- **Tag names after load** (`assets.c asset_tag_names_drop`, `level.c tag_name_runtime`): a campaign gameplay load gives the tag index's string table back after it ends (the rows and classes stay); only the names the game asks for while playing stay (HERO_MODELS, the a10 cryo tube, the oxy tank). Every loader reads the whole index again (`tag_index_needs_open`: load_assets, the FIREFIGHT and viewer loads, a scene's preload). Serial: `TAGNAMES: <KB> KB of tag names freed after load` before the HEAP row. Expected 150-190 KB on the big maps.
- **Render buffers early** (`level.c render_buffers_alloc`): taken right after the BSP's chunks are known, before the models, the body and the optional steps; the end of the load only grows them when a model part is bigger than the biggest chunk. The body's reserve counts only the bytes the buffers still need (`render_buffer_missing`), so they are not counted twice. `Render buffers: refused right after the BSP ...` when the early try fails (retried at the end, as before).
- **L2 on a30** (above): the enemies' base tier at Balanced. Serial: `RAM LADDER L2: <bsp> enemies load their base tier (OBJECT DETAIL Balanced)`.
- Boot rows to read: `TAGNAMES`, `Player body: RAM ...`, the LOADRAM rows and `HEAP after load` on a30_a / a30_b and b30 outside at Balanced, against b6.
