# RAM degrade ladder: tight maps shed OUR additions, never gameplay

Status: **design only, 2026-10-24, HEAD 3bbe7b8. Nothing coded, built or booted.** Written for the Ghost enable
([vehicles/GHOST_DESIGN.md](vehicles/GHOST_DESIGN.md) G5) but it holds for any later vehicle or script work that costs main RAM on a map.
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
only. Dialogue is **22050 Hz at HEAD, the retail rate** (`docs/AUDIO.md` "Audio quality": the port stored 11025 before e194d43; it is not an upsample but a restore),
music 22050 Hz, cutscene 44100 Hz mono (a downmix of retail stereo), title music 44100 Hz. A 33% cut (22050 -> 14,700 Hz) on a tight map frees **0 B of main RAM and 0 B of AICA RAM**;
it frees about 1.5 MB of c40's 4.5 MB `dialog.bin` on the disc and widens the ring half from 0.74 s to 1.1 s (ADPCM 11 -> 7.4 KB/s; the real-hardware crackle report in
`docs/AUDIO.md` "Real hardware: stream margins" is the same ring). So audio steps stay in the ladder **for disc and ring margin**, not for this problem. SFX downsampling frees AICA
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

| Step | What it drops (all are port additions or optional) | Frees, per BSP (today) | Player-visible loss |
|---|---|---|---|
| **L1 shadow proxy rows** | `shadow_proxy.pak` rows of the BSP's characters (`level.c shadow_proxy_attach`; read only for OBJECT SHADOWS WORLD SERIES / CALIBUR) | c40_b 18,620 B, d20_hangar 15,960 B, b40_a 15,960 B | WORLD SERIES / CALIBUR character shadows on this map fall back to the plain box; other shadow values already load none |
| **L2 character tier cap** | the heaviest character tier blobs (`models_b.pak` Balanced, `models_f.pak` Fidelity / Xtreme; `models.pak` is the Performance tier): characters of this map load at most the base tier. The floor counts the heaviest tier, so this lowers the floor, not a typical load | up to c40_b 40,224 B, d20_hangar 15,136 B, b40_a 68,320 B (heaviest minus `models.pak`) | OBJECT DETAIL Balanced / Fidelity / Xtreme show Performance characters on this map ("Characters: next load" hint says it) |
| **L3 player death body** | the Chief's body model + cyborg graph (`level.c player_body_load`, `player_body.py`); the loader already falls back to the camera-only dead camera when it is missing | **1,033,136 B** on each of the three (one step frees a megabyte) | the dead player's body is not drawn; the dead camera orbits as when the allocation fails. OpenCE shows the body, so this is a departure, cosmetic |
| **L4 object light grid** | `bsp/<name>.dcl` (`level.c:1598`: optional, objects get `default_object_lighting`) | c40_b 166,582 B, d20_hangar 124,988 B, b40_a 215,312 B | scenery, vehicles and characters lose the baked room lighting on this map (depth-cues feature) |
| **L5 audio, disc and ring only** | dialogue 22050 -> 14,700 Hz on this map (33%); cutscene / music rates | 0 main RAM, 0 AICA; disc about 1.5 MB (c40), wider ring margin | dialogue is slightly duller; also helps the real-hardware crackle |
| **L6 SFX class rates, AICA only** | `sfx_quality.json` steps down (A 16538 Hz -> B 11025 Hz) | AICA RAM only | none of the three maps needs it; the existing gate does it by itself |
| **L7 VRAM** | 256 px / hero-quality textures added by the port, the texture cap | unknown until a TEX row from a boot | only if a boot shows VRAM tight with vehicles on |

My order puts the small invisible steps first (L1, L2), then asks her to pick between the two big ones (L3 death body, 1 MB, seen only on death; L4 light grid, 125-215 KB, seen all
the time). Recommended default: **L3 before L4**; with the lead's own order (proxy, death body, tier) L2 and L3 swap, which changes nothing for these three maps because any map that
needs more than L1 + L2 takes L3 anyway.

### Numbers for the three maps with the Ghost (and every other vehicle of the map) enabled

| BSP | Shortfall (margin rule) | Steps taken | Freed | After |
|---|---:|---|---:|---|
| **b40_a** | none (+35 KB over the margin) | none | 0 | headroom about 99 KB |
| **d20_hangar** | 53 KB | L1 16.0 + L2 15.1 = 31.1 KB: still 22 KB short, so **L3** (1,033 KB) or **L4** (125 KB) | 1.06 MB with L3, or 156 KB with L1 + L2 + L4 | about 1.0 MB, or about 100 KB over the margin |
| **c40_b** | 95 KB | L1 18.6 + L2 40.2 = 58.8 KB: still 36 KB short, so **L3** or **L4** (166.6 KB) | 1.09 MB with L3, or 225 KB with L1 + L2 + L4 | about 1.0 MB, or about 130 KB over the margin |

Without the 64 KB margin rule: c40_b needs 31 KB, covered by L1 + L2 alone (58.8 KB); d20_hangar needs none (11 KB spare); b40_a none.
**Every step taken (L1-L4) frees about 1.26 MB on c40_b, 1.19 MB on d20_hangar, 1.33 MB on b40_a.** All three fit with room, so **no gameplay item has to give for RAM**.
Caveats that keep this honest: (1) the floor is a sum of resident data, not a measured peak (VERBOSE `PEAK RAM` is, on a console); (2) the enable costs are estimates until G5 step 0;
(3) the floor counts the heaviest OBJECT DETAIL tier and the heaviest shadow setting: a player on Performance + a plain shadow setting already has L1 and L2 for free; (4) VRAM is not
measured; (5) the same sum for the maps the lead has not asked about (a50, c10, c20, d40, b30) is not done here.

## 4. Where the ladder lives: data, not code

- **`tools/assets/ram_ladder.json`** (one file, per map, per BSP): `{"c40": {"c40_b": ["shadow_proxy", "tier_cap:base", "death_body"]}}`. The steps are the names above (`shadow_proxy`, `tier_cap:<base|balanced>`,
  `death_body`, `light_grid`, `dialogue_rate:14700`, `sfx_rate_cap`, `texture_cap`). An absent BSP degrades nothing.
- **Converters read it.** `build_map.py` passes the BSP's step list to the pieces that already write the files: `shadow_proxy.py` omits the rows, `export_object_lights.py` writes no `.dcl`,
  `convert_models.py` writes no tier blob rows for that BSP's characters beyond the cap, `convert_audio.py` takes the dialogue rate for that map's `dialog.bin`.
- **The runtime reads a flag word, not a rule.** Steps that are a runtime choice (the death body, the tier clamp) go in one `u16` per BSP in the BSP's existing header (or `<map>.dccp`; the
  format change is a field added at an unused tail, `SAVE_VERSION` stays). `level.c player_body_load` and the tier selection test the bit. No map name appears in `src/`.
- **`campaign_floor.py` verifies it.** It subtracts each listed step's bytes from the floor, adds the map's measured `vehicles.bin` / hull bytes, and fails the build when a BSP's headroom is
  below the margin; it also fails when a step is listed that frees 0 B (stale manifest) or a tight BSP lists nothing. Test: `tests/test_ram_ladder.py`, plus the existing `FLOOR_CEILING` pin.
- **A tight map degrades by editing the manifest**, and the staging log prints "c40_b: shadow_proxy, tier_cap:base (freed 58,844 B)" so a tester knows which of our additions it lost.

## 5. Open questions for Emerald May

1. **Which big step first on a tight map: the death body (1 MB, seen only when the Chief dies) or the object light grid (125-215 KB, seen all the time)?** Recommended: the death body.
2. Is **Performance-tier characters on c40_b / d20_hangar when the player picked Balanced or higher** acceptable (L2)? It is only needed if the margin rule is kept and L1 is not enough.
3. **Keep the 64 KB margin rule** for tight maps? Without it c40_b needs only L1 + L2 and d20_hangar nothing.
4. Dialogue 33% cut (L5) only if the disc, not RAM, runs short: yes?
