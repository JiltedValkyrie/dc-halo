# F-XP-SHORT-SLAYER, 2026-11-09

Branch `feature/crossplay-short-slayer-20261109` from `2aae8622`. Halo only.

## Problem

`src/net/opence_content.c:rules_match` demands the literal stock Slayer bytes.
The VPS TEST2/TEST3 hosts advertise "Quick Slay" (base slayer, teams off,
score_to_win 10, respawn_time 3 s, options time_limit 5), so the client
refuses them with BAD_RULES. Needed for a short cross-platform kill recording.

## Change

One value set, not a bypass. `rules_match` computes `short_slayer` true only
when all three are exact:

| Field | Compact offset | Stock | Quick |
|---|---|---:|---:|
| `universal_variant.respawn_time` (s32, ticks) | map_rules[156 + 24] | 0 | 90 (3 s) |
| `universal_variant.score_to_win` (s32) | map_rules[156 + 40] | 15 | 10 |
| `game_variant_options.time_limit` (s16, minutes) | ending[8] | 0 | 5 |

When true, only those three bytes' expected values change. Every other byte of
the 80 variant and 44 option bytes, including the high bytes of all three
fields and reserved bytes, is still compared as before. A partial preset
(for example score 10 with respawn 0) keeps `short_slayer` false and fails
against the stock bytes. Map, roster, dedicated-host flags, vehicle set,
loadout, capability and ticket checks are untouched; SLAYER, ON_FOOT and
ON_FOOT_WEAPONS keep their own contracts with the quick values layered on.
The load ticket's settings CRC covers the raw bytes, so a quick ticket is not
valid for stock rules and the reverse.

## OpenCE trace

Pin `729a5af1` (canonical server fork; default OPENCE_SOURCE may lack it).
`source/game/game_engine.h:66` universal_variant, `:247` game_variant_options.
Compact record omits the 24-byte description, so native offset - 24 = compact.
Server config for the preset is base "slayer", [universal] teams false,
score_to_win 10, respawn_time 3 s; [options] time_limit 5.

Host owns score, clock and postgame: `opence_level_authority.inc:mp_native_rules`
copies host scores and `game.over`; the native frame never calls local `mp_tick`,
and the Slayer HUD shows no limit (only Race reads `v.score_to_win`). The local
placeholder `mp_variant_slayer` (15 points) is not consulted for ending.
No HUD or level.c change is needed; none made.

## Tests (not run in this lane)

- `tests/opence_content_test.c --short`: 29 value cases (whole preset, one or two
  of three, off by one, high bytes, 16-bit and 32-bit extremes), every
  rule byte flipped on a quick record, roster/host/map/state checks, the three
  profiles, ticket binding.
- `tests/test_opence_content.py::test_native_oracle_and_c_gates` builds the quick bytes
  with the real OpenCE builder (sets the three struct fields, then options
  default) and asserts exactly three bytes differ (native offsets 48, 64, 104).
  Needs OPENCE_SOURCE at the pin; skips otherwise.
- `test_short_slayer_is_exact_and_narrow`: source pin, runs without OpenCE.

Commands for Lead:
`python -m unittest tests.test_opence_content tests.test_opence_lobby tests.test_opence_stock_maps`
plus tests/test_no_local_paths.py. No gameplay file changed, so a10 golden not needed.

## Cost

Estimate: three compares and three conditional bytes in one function, about
+100 to 150 B SH-4 text. Data, BSS, heap, VRAM, AICA 0 B. Measure from the
object diff of `opence_content.o`. No persistent state.

## Open

Boot on the VPS TEST2/TEST3 list row, one kill match against a PC client, and
the 2 MiB free / UPFAIL gate. No version, campaign (55%) or MP (0.30) credit.

## Lead validation

19 focused tests passed; one optional private export check skipped. The executable native oracle remains pinned to OpenCE 899219cc; 729a5af1 is the live server fork. The universal/options fields used here have the same layout. The oracle models the preset; actual advertised bytes remain a live-join gate. Strict/fast and ASan lobby, probe-clock and probe-lifecycle checks passed. Parity and Scholar found no code blocker; both hold campaign 55% and MP 0.30. No full game image, hardware acceptance, or kill proof yet. The legacy non-POC probe settings path remains intentionally on-foot only; this recording build enables the native POC path, which checks all three profiles.
