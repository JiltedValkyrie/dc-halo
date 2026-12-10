# Spartan colours and a female Spartan (Scholar, 2026-11-03; her note 10, P2). Lore and data only; Cortana judges assets, Parity the profile code.

## CE armour shades: OpenCE "saved games/player_profile.c":199 profile_color_table, 18 rows (NUMBER_OF_AVAILABLE_PRIMARY_COLORS 18; first 3 = "good random", first 17 = random pool)

| idx | name (Xbox profile menu) | RGB hex |
|---|---|---|
| 0 | White | FFFFFF |
| 1 | Black | 000000 |
| 2 | Red | FE0000 |
| 3 | Blue | 0201E3 |
| 4 | Gray | 707E71 |
| 5 | Yellow | FFFF01 |
| 6 | Green | 00FF01 |
| 7 | Pink | FF56B9 |
| 8 | Purple | AB10F4 |
| 9 | Cyan | 01FFFF |
| 10 | Cobalt | 6493ED |
| 11 | Orange | FF7F00 |
| 12 | Teal | 1ECC91 |
| 13 | Sage | 006401 |
| 14 | Brown | 603814 |
| 15 | Tan | C69C6C |
| 16 | Maroon | 9D0B0E |
| 17 | Salmon | F5999E |

Rule (game_engine.c:7320 game_engine_player_get_change_color): Team game = Red (team 0) / Blue (team 1) from the globals, player colour IGNORED; free-for-all = the profile primary colour above. The colour is the cyborg's change-colour channel (armour plates), visor and undersuit stay. So hardware note 9 "nobody is red or blue" = the port not applying the team change colour; note 10 shade pick = this 18-row list, nothing new. Bots: give each bot row a colour from the pool (MP_BOT_NAMES.md order: Zealot Maroon, Ultra White, Ranger Sage, Bravo Orange, Echo Pink, Kilo Yellow, Tango Purple) in free-for-all; teams override.

## Female Spartan

Canon: CE's playable cyborg is one model (John-117 body). No female Spartan model exists in CE, H2 or their shared tags; Halo 3 (2007) is the first game with a female Spartan body (voice + model), Reach the first with full choice. Our H2 library (tools/assets/h2_chief.py: masterchief + SMG; h2_objects.py: MP scenery / machines; h2_cortana.py): male Chief only. So "Female" = a NEW asset, not a swap.

Options, cheapest first:
1. **Voice only**: female Spartan death set, same model. Canon-safe (Halo 3 does exactly this on the same armour shape). CE's own set is death only (sound\dialog\chief\deathquiet 7 perms + deathviolent 16 perms, about 150 KB at 11 kHz ADPCM; no pain lines at all, unit_dialogue.c:733). A female mirror: 2 + 4 perms about 40 KB minimum, full 23 perms about 150 KB; no VRAM.
2. **Proportions on the same mesh**: scale the CE cyborg skeleton (shoulders -6 %, hips +4 %, height -3 %) at load, same textures, same anims. VRAM 0, RAM 0 if done as node scale on the bind pose. Cortana says if it reads at 640x480; animation foot sliding risk.
3. **New body mesh**: a Cortana cut (Blender) of the cyborg with a female torso, own texture page. Second resident biped body: about the cyborg's cost again (models_x + bitmaps, Cortana numbers). Not for Disc 3 b-series.

My call: option 1 now (name + voice + colour is what H3 and Reach give; model shape is secondary), option 2 if Cortana shows a shot that reads, option 3 never before v1.0. Profile field: Male / Female 1 bit + colour 5 bits + name fits her HALOCFG v43 row (session or save is Parity's).
