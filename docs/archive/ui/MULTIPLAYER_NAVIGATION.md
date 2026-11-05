# Multiplayer navigation candidate (2026-11-04)

User-requested hub from the supplied reference: FIND MATCH, LOCAL, HEAD-TO-HEAD, divider, CUSTOMISE, GAME OPTIONS. Existing FEET FIRST and DOSSIER rendering reused. No new theme, artwork or save format. Campaign 55%, multiplayer 15% unchanged.

| Page | Behavior |
|---|---|
| MULTIPLAYER | FIND MATCH, LOCAL and GAME OPTIONS open their pages. HEAD-TO-HEAD and CUSTOMISE remain visible but guarded. |
| FIND MATCH | CROSSPLAY OFF by default; existing native mode toggle when disconnected. JOIN opens existing address form. HOST opens shared setup only with CROSSPLAY OFF. |
| LOCAL | Existing six match settings, then START. Active link closes and its worker is reaped before offline launch. Back cancels a deferred launch. |
| GAME OPTIONS | Same six values, no launch row. Hub reads DEFAULT only when all six match defaults. |
| HOST setup | Same fields; HOST starts existing lobby. Native host remains guarded even if a stale setup page is injected. |
| HOST / JOIN lobby | Existing protocol, address edit, status, ticket and cleanup paths. Back ends session and returns to FIND MATCH; another Back returns to hub. |

CUSTOMISE displays the current callsign from existing profile state (new profile default SPC); no editor or profile-save expansion exists in this slice. HEAD-TO-HEAD interpretation remains unresolved; user explicitly excluded split-screen. Neither row fabricates functionality. FIND MATCH JOIN now opens the signed browser (DIRECTORY_RUNTIME.md) with REFRESH and DIRECT CONNECT; guarded hub rows offer BACK only. Bots/team/skill settings remain shared with local setup; current network protocol retains its existing two-human/no-bot limits.

## Source boundary

OpenCE `port/linux/game/menu_functions.c` `multiplayer_mode_set` (line 3260) separates browser, direct-link and host selection; `multiplayer_host` (3285) enters hosting. `source/interface/ui_widget_event_handler_functions.c` `network_game_start_new_server` (3537) owns client/server creation and failure disposal; `multiplayer_type_menu_initialize` (2048) starts with one player. This change adapts the user-requested navigation around existing DCE paths, rather than adding gameplay or altering admission. Direct address is the existing documented F-NET-JOIN-UI departure.

Reuse `mp_row` as page-local selection; deterministic Back restores parent row. New MP page IDs remain outside campaign enum. `menu_t`, network state, saved bytes and allocations do not grow. All new MP pages use the multiplayer version and link-blink predicate.

## Cost and evidence

Baseline d0b2f39d, KOS SH-4 GCC, existing O2/fast-math flags, two changed translation units only. `sh-elf-size` text includes code and read-only data; these are object deltas, not a final linked-image or runtime-memory measurement.

| Build | menu text delta | menu_draw text delta | Total | data/BSS delta |
|---|---:|---:|---:|---:|
| Campaign | 0 B | 0 B | 0 B | 0 B |
| DC multiplayer | +484 B | +1444 B | +1928 B | 0 B |
| Native-enabled multiplayer | +580 B | +1402 B | +1982 B | 0 B |

Campaign allocated object bytes compare identical for both translation units. Native `menu_update` stack remains 976 B; `draw_page_body` rises 692 -> 696 B. This is a compiler frame estimate, not a measured high-water stack. New menu state/heap/VRAM/AICA: 0 B. User explicitly authorized implementing current features without offsets on 2026-11-04; carry exact costs and fit risks into final PR. Existing loaded-map RAM floor and VRAM reserve still need final image/runtime verification.

Scoped checks: 27 Python tests covering menu navigation, mock DC sessions, native lifecycle, rendering components and version handling; 2 no-local-path tests. Real-font overlap sweep: 19,388 page states, zero problems. Native lifecycle includes strict/fast/ASAN paths; latest added cases cover stale native host setup and cancellation of LOCAL during native worker cleanup. Host renderer produced 12 states per theme through actual menu_draw/menu_sink_frame and built fonts; Designer reviewed hierarchy and requested the scoped PC limitation wording, now applied. Parity source/lifecycle review PASS. No image built, emulator opened, console booted, performance measured or network-play acceptance claimed here.

Remaining target work: browser proof on a real guest and host, actual MP profile editor, resolved HEAD-TO-HEAD design, final runtime/menu acceptance. This checkpoint implements navigation only and is not the full final target.
