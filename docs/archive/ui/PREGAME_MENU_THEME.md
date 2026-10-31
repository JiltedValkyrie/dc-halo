# Pre-game menu theme and MESSENGER plan

Date: 2026-10-28. Status: detailed design; implementation pending. User approved visual direction and requested this plan. No code or asset work claimed complete.

## 1. Authority and references

- Visual references: user's attached twelve-screen contact sheet and large OUTPOST // MESSENGER image, supplied 2026-10-28. These images exist in conversation; no repository copy assumed.
- Approved look: navy translucent panels, thin blue angular borders, cyan focus outlines, quiet metallic details, large scene artwork, compact white text, separate identity graphics.
- User restriction: no SEGA logo, no BUNGIE logo, no Dreamcast logo or spiral. Applies to title, header, footer, controller art, backgrounds, icons, previews, and generated source art. Text HALO DREAMCAST EVOLVED allowed on title.
- Keep UNSC identity as its own graphic. Keep large title mark and compact project mark as separate graphic entities. Never replace forbidden marks with lookalike spirals.
- Reference pictures guide appearance. Actual source supplies page contents, controls, characters, locations, unlocks, and values.
- Earlier chat claim that images failed was wrong as a statement about what user saw. These supplied images now provide explicit visual reference.
- OUTPOST is an existing DCE layer. No invented OpenCE authority for OUTPOST features. For campaign, pause/resume, shared UI behavior, or resource lifecycle implementation, trace relevant functions/callers under OPENCE_SOURCE before changes; record trace in implementation notes. This document claims no completed OpenCE trace.
- Read PERF_PLAN before render/performance work. Its old dev-image naming is superseded by current VERSIONING and user rule: numbered release images only.

## 2. Scope and fixed decisions

Deliver coherent visual treatment for every current pre-game page, associated dialogs, credits, and story readers. Shared pause widgets must remain functional; gameplay HUD redesign and future multiplayer transport remain separate work.

Keep current navigation, launch actions, settings values, save rules, unlock rules, and sound behavior unless this plan explicitly proposes a change. Approved functional additions: shared keyboard for TAG and Friend ID; typed roster conversation alongside existing preset topics; MESSENGER presentation.

No new NETWORK menu, online presence, timestamps, friends service, skulls, campaign intel counter, best times, Forge interests, or new facilities inferred from pictures. No canon character substitutes for existing OUTPOST cast. No reference's Delta Halo / Outpost Bravo setting copied into actual OUTPOST setting.

Artwork must remain independently editable and replaceable. Whole screenshot never becomes runtime menu background with buttons, text, or HUD baked into it.

## 3. Current implementation evidence

| Source | Established behavior / design consequence |
| --- | --- |
| src/menu.h menu_page_t | 31 page states; inventory below covers all, with pause/help marked shared/in-game |
| src/menu.c menu_update | Owns focus, Back, selection, save and launch decisions; keep state ownership here |
| src/menu_draw.c draw_page_body | Dispatches pages; each page remains data-driven draw function |
| src/menu_widgets.h mw_sink_t | Rect/text/width/optional glow only today; image drawing needs explicit extension |
| src/menu_sink_frame.* | CPU frame sink for title menus |
| src/menu_sink_hud.* | Quad sink used for shared in-game presentation |
| src/scene.c scene_init, scene_render, scene_shutdown | Loads logo/scene, uploads UI texture, draws scene and logo; frees menu resources before levels |
| docs/archive/ui/MENU_LAYOUT.md | 640x480 coordinates, existing font roles, safe region, dirty redraw, fitting and wrapping rules |
| src/outpost_chat.h oct_rules, oct_parse, oct_reply | Phrase/keyword matching, entity slots, authored replies and gates; no general regex engine |
| src/outpost_talk.c outpost_talk_pick, reply | Presets directly select topic/slots; displayed prompt does not pass through typed parser |
| src/firefight_chat.h FFC_TEXT_MAX | Current typed line limit 40; reference's 80 is not current capability |
| src/outpost_share.h opsh_alphabet | Exactly A-Z, a-z, 0-9, +, /; eight case-sensitive symbols with CRC-12 |
| src/menu_draw.c page_op_talk | Existing newest-tail selection still draws from top; true bottom anchor needs new layout |
| tools/menu_screens.py; tests/menu_draw_render.c | Existing host screenshot route; use actual drawing path for validation |

Source remains active worktree. Re-read affected functions at implementation start. Existing uncommitted changes belong to ongoing work; preserve through commit or explicit backup before editing those files.

## 4. Visual system

Proposed tokens, adjustable after native-resolution review:

| Token | Proposed value / rule |
| --- | --- |
| Background | Near black/navy #040C18; scene visible where no reading surface |
| Panel | Navy #081526, high enough opacity for text over bright landscape |
| Border | Muted blue #315B79; 1 px base line at 640x480 |
| Focus | Cyan #39D9FF; 2 px outline plus restrained fill/glow |
| Main text | Near white #F0FAFF |
| Secondary text | Pale blue #BED6E6 |
| Disabled | Muted blue-grey; distinct from selected state without relying on color alone |
| Warning | Existing amber role; warning text explains why |
| Player bubble | Blue #1260CE, white text |
| Other bubble | Light grey #D8DDE2, black text |

Reuse existing fonts first. Test lowercase, punctuation, + and / before any new font asset. Avoid tiny artificial text copied from generated pictures. Use existing fit/wrap helpers and measured glyph widths.

Angular panel corners remain small; decoration never consumes text space. Common selected row, tab, chip, scrollbar, modal, key, and bubble use same thickness and palette. Static background texture may contain subtle grain; avoid full-screen animated scanlines.

Header: compact project mark left, page title/breadcrumb, optional selected character/status. Footer: UNSC wordmark/emblem where space permits, input hints, existing status/build information. No banned brand area retained as empty visual obligation.

## 5. Coordinates and composition

Baseline remains current logical 640x480. Preserve screen-shape transform for 4:3, 16:10, 16:9; avoid independently stretching portraits or keys. Review final displayed aspect, not only raw frame.

- Proposed action safe bounds: x 24..616, y 24..456. Existing stricter layout bounds win until native screenshots show fit.
- Header roughly y 24..76; page title/breadcrumb y 80..110; body y 116..404; footer y 412..456.
- Standard page: selection list left, detail/art card right. Dense values use current two-line row machinery.
- Campaign/briefing: landscape banner in card, title and text below; dynamic settings remain separate widgets.
- OUTPOST hub: six tiles, three columns by two rows when readable; selection order and actions follow current hub data.
- MESSENGER at 640x480: compact recipient header; thread roughly y 112..250; composer y 258..286; keyboard y 294..410; footer below. Full portrait sidebar from wide reference collapses to small avatar/header at this width.
- Keyboard height prioritized over large portrait. Thread must retain at least one complete exchange at ordinary line lengths.
- Large reference image is art direction, not instruction to cram its full sidebar and 80-character composer into 640x480.
- Content clipping explicit per viewport. Text layouts computed before drawing. Overflow never hides selected row or active key.

## 6. Full screen inventory

Every row needs a native-resolution proof image and input/state review. Values come from current code, never generated mock text.

| Page / flow | Treatment and required states |
| --- | --- |
| PAGE_TITLE | Large separate HALO DREAMCAST EVOLVED mark; scene art; existing start prompt, build string, debug status; controller/keyboard variants |
| PAGE_MAIN | Existing ordered actions as icon rows; selected action note; compact logo; preserve conditional entries including credits/gallery/music routes |
| PAGE_CAMPAIGN | Actual level list, supported difficulty/launch rows; selected mission banner; available/locked/current save states |
| PAGE_SETTINGS | Actual setting rows and notes; values and session-only/debug visibility preserved; no invented category redesign |
| PAGE_VIDEO | All five tabs DISPLAY/WORLD/OBJECTS/REFLECTIONS/EFFECTS; existing quality values, costs, notes, availability; screenshot every tab |
| PAGE_CONTROLS | Current scheme/invert/sensitivity/remap/guide/default actions; selected scheme controller art; actual mappings |
| PAGE_REMAP | Action list, two binding slots, capture state, conflicts if supported, restore action; no invented buttons |
| PAGE_GUIDE | Scheme-specific diagram plus separately drawn callout labels; bindings follow controls data |
| PAGE_VMU | Existing per-controller VMU options; separate VMU/controller illustrations; unavailable device state |
| PAGE_VIDEO_CONFIRM | Existing confirm/revert behavior and timer, if present; centered modal or dedicated page per current flow |
| PAGE_WIDE_TEST | Preserve live mode test and actual acceptance flow; geometry accounts for existing wider frame |
| PAGE_SCHEME_ASK | Existing scheme question with unbranded controller diagram and selection cards |
| PAGE_SCHEME_WARN | Existing adapter warning text/actions; clear warning card; no new approval step |
| PAGE_FIREFIGHT | Actual arena/side/difficulty/player and other supported rows; selected arena banner; launch state |
| PAGE_FF_SCORES | Existing records, scores and empty states; readable aligned columns |
| PAGE_FF_CODEX | Existing bot/reference entries; separate portrait/icon with scrollable details |
| PAGE_DISCOG | Actual albums/tracks and playback state; album art separate; no fake DISC feature |
| PAGE_OUTPOST | Current six hub actions; individual tile images and text overlays; current supply/progress only |
| PAGE_OP_PROFILE | Actual TAG, Friend ID visibility, colour, gender, interests, backstory and other existing rows; creation versus made-profile locks |
| PAGE_OP_INTERESTS | Existing sixteen choices, existing three-pick cap; separate icons optional; clear chosen/disabled state |
| PAGE_OP_ROSTER | Actual people/imports and slots; locked silhouette, recruitable, recruited, assigned, full capacity, send-home states |
| PAGE_OP_IMPORT | Shared keyboard, eight-symbol case-sensitive code, current decoder errors, confirm and full-roster/send-home flow |
| PAGE_OP_BASE | Actual six facilities, levels/costs/unlocks and PRACTICE; selected facility illustration; locked, affordable, unaffordable, maxed |
| PAGE_OP_CODEX | PEOPLE and ARCHIVE; selected person card or document list; real names and authored text |
| PAGE_OP_TALK -> displayed MESSENGER | Same selected person; QUICK CHAT and TYPE MESSAGE; shared conversation thread and recipient avatar |
| PAGE_OP_STORY | Actual story document/progression list; separate selected chapter art |
| PAGE_OP_CONTRACTS | Actual contract list, lock/completion state; selected contract card |
| PAGE_OP_BRIEFING | Existing mission text/art and DIFFICULTY/START choices; required long-text cases |
| PAGE_OP_ARMOUR_UP | Existing tier/service/unlock facts; independent armour illustration; continue action |
| PAGE_OP_REWARD | Existing simulator unlock notice and continue flow; dedicated reward art optional |
| PAGE_PAUSE | Shared theme compatibility only; preserve resume/settings behavior; avoid pulling pre-game art into gameplay memory |
| PAGE_HELP | Existing scripted help behavior; shared type/panel treatment only |
| Load error modal | Existing full error text and OK dismissal; background dim; no lost input or clipping |
| OUTPOST reader, outside page enum | Existing opening/chapter/ending art and text scroll; reader navigation/progression retained |
| Credits, outside page enum | Preserve existing textual credits and roll; forbidden graphic logos absent; no deletion of attribution text implied |
| DREAMCAST MAGIC/gallery, outside page enum | Shared chrome at entry and existing panels; preserve viewer tools; do not invent new content |

## 7. Independent graphic asset contract

Each graphic gets stable ID, standalone editable source, export, logical bounds, anchor, alpha mode, content owner, source/provenance, and fallback. Atlas packing allowed as build optimization; does not merge authoring entities or lose IDs.

Proposed source root: tools/assets/menu_theme/. Proposed generated output: assets_build/menu/theme/. Final package location decided with current disc staging. Neither directory assumed created by this plan.

| Asset family / example ID | Source and intended use |
| --- | --- |
| brand/title | Transparent large project title graphic; only title layout |
| brand/compact | Independently composed small project wordmark; headers |
| insignia/unsc_emblem | Transparent UNSC emblem; separate from wordmark, frame, portrait |
| insignia/unsc_wordmark | Small UNSC text graphic; footer/header |
| backgrounds/title, menu, outpost | Art-only scenes; no interface, titles, captions or publisher marks |
| campaign/banner/<map-id> | One real mission image per current map; independent crop metadata |
| arenas/banner/<arena-id> | Actual FIREFIGHT/OUTPOST arena previews |
| outpost/tile/<action-id> | Six independent hub illustrations |
| outpost/portrait/<roster-id> | Correct cast depiction, with small avatar derivative; no Chief substituted for everybody |
| outpost/silhouette/<body-kind> | Separate locked/unknown portraits; do not reveal locked character identity |
| outpost/facility/<facility-id> | One illustration per existing facility |
| outpost/armour/<tier-id> | Actual supported tier depiction; keep progression data in code |
| story/<document-art-id> | Existing story art retained as separate resources; reuse IDs where suitable |
| controller/<scheme-id> | Unbranded controller/keyboard/mouse diagram, no labels baked in |
| input/<button-id> | Separate physical button glyphs; actual Dreamcast/keyboard semantics |
| icons/<semantic-id> | Campaign, roster, base, codex, profile, audio, video, import, lock, supply, etc. |
| music/<album-id> | Independent existing album cover; preserve applicable credits |
| frame/corner, edge, focus | Small reusable pieces only if procedural rendering cannot supply needed look |

Prefer SVG/vector source for logos/icons and simple frame motifs; PNG source for painted backgrounds/portraits. Runtime converter chooses supported texture format. Transparent exports have clean edges, no solid matte or baked drop-shadow bleeding.

Art-only backgrounds may depict world insignia, but UI UNSC badge remains independently placeable. Controller callouts, character names, roles, status, row labels, values, and costs always live text.

Manifest fields: id, category, source, output, logical_size, texture_size, content_rect, anchor, alpha_mode, pixel_format, atlas_group, fallback_id, residency_group, provenance, revision. Store dimensions/bytes from export, never hand-maintained guesses.

Missing art: plain themed panel plus text; missing portrait: silhouette; missing logo: project text; missing controller art: bindings list. Missing resource must not block navigation or launching.

## 8. Asset production and review

1. Inventory current logo, scene, fonts, story pictures, album images and icons. Mark reuse/redraw/new; retain originals.
2. Establish frame, compact mark, title mark, glyphs and typography at 640x480 first.
3. Produce art-only backgrounds and mission/facility images. No whole-screen raster UI delivery.
4. Produce roster portrait/silhouette set from actual roster identities and supported appearances.
5. Produce unbranded controller diagrams; overlays come from actual scheme mappings.
6. Export sources through deterministic converter; validate alpha, bounds, naming, dimensions and provenance.
7. Review contact sheets for asset consistency, then compose real host menu screenshots.
8. Compare all source/export previews for prohibited logos, including small controller badges and background corners.

Generated art may serve concept/source illustration. It is not authority for text, character identity, logos, maps or gameplay. Use imagegen skill when creating raster art; keep authored vector/code assets in their native workflow.

## 9. Keyboard specification

One input component, separate from destination page. Three policies: TAG, FRIEND ID, CHAT. Later multiplayer may reuse input/rendering without networking dependency here.

True QWERTY rows: digits 1 2 3 4 5 6 7 8 9 0; Q W E R T Y U I O P; A S D F G H J K L; Z X C V B N M. Preserve staggered row geometry. Never wrap QWERTY into arbitrary eight-column chunks as earlier mock text did.

All 64 Friend ID symbols reachable: 26 uppercase + 26 lowercase + 10 digits + '+' + '/'. SHIFT/case toggle supplies both letter cases; + and / remain explicit reachable keys. Sixty-four symbols does not require sixty-four tiny simultaneous cells. Alphabet ordering for codec stays unchanged regardless of visual key order.

Chat punctuation extension includes period, comma, question mark, exclamation mark, apostrophe and hyphen; space is separate action. Symbol layer may hold punctuation/+ and / when screen width needs it. Layer labels show current state. All actions available with ordinary Dreamcast controller.

Action row: SPACE, BACKSPACE, CLEAR, CASE/SYMBOLS, mode-specific SEND/DONE/IMPORT. Fit by splitting action row if needed; no microscopic labels. QUICK CHAT mode control sits above composer/thread rather than consuming a mandatory character position.

| Policy | Limits and validation |
| --- | --- |
| TAG | 1..4 characters; uppercase/digits; hyphen only existing allowed positions; grey lowercase and all disallowed punctuation/space; preserve existing reserved/banned validation |
| FRIEND ID | Exactly eight symbols; case-sensitive; no spaces/punctuation outside alphabet; keep existing normalization and error wording; reuse decoder, never alter CRC |
| CHAT | Proposed initial limit 40, matching FFC_TEXT_MAX; count real stored characters; no 80-character claim until entire input/parser/log path extended and verified |

TAG default case uppercase. Lowercase stays visibly unavailable in TAG mode; do not silently reinterpret Friend ID case. Hyphen disabled at invalid insertion positions. Confirm checks whole TAG, since individually allowed keys can form refused callsign.

D-pad moves spatially; vertical move picks nearest key center, deterministic ties; horizontal row wrapping consistent. Disabled keys visible but activation rejected with existing feedback. Start with explicit neighbor metadata if easiest; no new vector math needed.

A selects highlighted key. B leaves keyboard to previous focus while preserving draft; leaving edit uses existing page save/cancel semantics as applicable. Backspace always visible. Optional X shortcut requires extending input plumbing deliberately: current menu inputs expose directions, accept/back, L/R tabs only. Do not promise LB/RB or right stick on standard controller.

Holding direction uses existing repeat cadence. Character insertion only on deliberate activation; avoid duplicate sends from held A. Sending empty/whitespace message disabled. CLEAR clears draft only. Physical keyboard text input routes through same policy; navigation keys never become text.

Friend ID currently decodes on eighth symbol. Preserve that trigger initially; successful code leads to existing confirmation. Optional submit-button change must be explicitly recorded before implementation.

## 10. MESSENGER behavior

Display title MESSENGER. Recommended mode names QUICK CHAT and TYPE MESSAGE. Alternatives for art review only: TOPICS / KEYBOARD, or PICK A MESSAGE / WRITE A MESSAGE. Default recommendation remains QUICK CHAT / TYPE MESSAGE; remember mode during same menu session.

Both modes share recipient, thread and memory. QUICK CHAT keeps current topic and slot selection. TYPE MESSAGE parses raw draft through oct_parse then calls shared reply path with parsed topic/bot/interest/arena. Existing presets retain direct topic dispatch; do not round-trip labels through phrase parser.

Correct earlier explanation: preset prompt text does not currently provoke parser match. It is logged alongside explicitly selected topic. Existing parser still makes typed input viable.

Shared reply path must preserve affinity caps, per-run rewards, romance gates, unlock visibility, memory flags, repeat avoidance and fallback. Validate entity slots against current accessible roster; parser recognizing a name must not expose locked data. UNKNOWN/blank input must not accidentally grant trust. Audit imported-bot handling against latest source before exposing imported conversations.

Thread chronological top to bottom. Newest bubble rests at bottom; older bubbles grow upward. Player asks first, reply appears below it. Your bubbles right, blue/white; theirs left, light grey/black. Notes such as affinity change centered neutral text, neither speaker color.

Wrap by pixel width and preserve sender per message. Bubble max width about 75% of thread. Keep padding/tails separate geometry. Measure total visible bubble heights, then bottom-anchor group; clip older messages through viewport. Scrollback preserves reading position when new reply arrives; indicator offers return to newest. No fabricated wall-clock timestamps.

Selected roster recipient remains visible as name plus avatar/silhouette. No invented Online/Offline indicator for bots. Existing roster state may be shown with its actual meaning. Message example text in reference is illustrative, never inserted as a canned engine response.

Draft visible above keyboard; successful send appends once and clears once. Mode switch preserves draft. Closing page follows existing log lifetime initially; persistent inbox/save format is not introduced. Failure to load reply data retains current clear error handling.

## 11. Render and resource architecture

Extend mw_sink_t with optional image callback taking stable asset ID, destination rectangle, source region and tint/alpha. Keep host sink, CPU frame sink and HUD sink behavior defined. Missing callback uses text/geometry fallback. Data page functions never own raw PVR pointers.

Theme asset registry owns loading and release. Separate shared persistent menu set from current page family set. Load selected banner/portrait as needed; do not load all mission art and every character into VRAM at once.

Keep initial renderer's dirty redraw architecture. Existing scene UI staging copy and 1024x512 ARGB4444 texture each cost 1,048,576 bytes. New graphics add to existing scene/logo memory; budget total, including staging and duplicate CPU copies.

Illustrative uncompressed 16-bit texture costs: 512x256 = 256 KiB; 256x256 = 128 KiB; 128x128 = 32 KiB; 512x512 = 512 KiB. Manifest reports padding and format costs. These are arithmetic examples, not approved residency budget.

Before committing runtime format, measure free/peak main RAM and VRAM on title, campaign, roster, messenger, gallery entry, level launch, return. Set hard per-group budgets from measured headroom. No invented claim that entire new set fits.

Preferred first path: extend current composition minimally, reuse assets and dirty redraw. Direct textured quads for static art only if layer ordering and memory results justify; no wholesale renderer rewrite bundled into theme.

Layer order: world/background; dark reading scrims; panel fills; artwork within panels; borders/focus; text and icons; modals. Define one compositor order shared by screenshots and console. Logos currently drawn above frame must be deliberately integrated so they cannot obscure modals.

Load/release ownership explicit: init shared registry; acquire page group on transition; release previous group after no draw references; shutdown before level; reconstruct on return. Failed/partial loads unwind only owned resources. Preserve stream/music lifetime. Trace OPENCE_SOURCE lifecycle callers before implementation, document concrete Dreamcast adaptation.

No per-frame asset reads, decompression, allocation, or full CPU redraw for decorative pulse. Cursor blink and focus animation use existing lightweight path where possible. SH4ZAM first if any new interpolation/vector math becomes needed.

## 12. Implementation sequence and deliverables

| Phase | Work | Exit evidence |
| --- | --- | --- |
| P0 baseline | Preserve dirty work; re-audit enum/routes/assets; capture current host screenshots and input flows; lifecycle source trace | Complete route/state inventory, baseline screenshots, trace notes |
| P1 design system | Native layout templates, palette/fonts, logo restrictions, asset manifest/schema | Title/list/card/video/roster/messenger proofs at all supported shapes |
| P2 art separation | Export independent brand, UNSC, scenes, banners, controller, portraits/silhouettes/icons | Individual sources/exports, contact sheet, provenance, byte report |
| P3 graphics foundation | Image sink/registry, fallback, clipping, layer ordering, measured residency | Host/console-compatible sinks; missing-art and lifecycle checks |
| P4 shared pages | Title/main/campaign/settings/video/controls/VMU/dialogs | Every current row/value accessible; diagrams match bindings |
| P5 OUTPOST and FIREFIGHT | Hub/profile/interests/roster/base/story/contracts/briefing/codex/rewards/music/records | Complete page inventory covered with real data |
| P6 keyboard | Reusable editor, policies, QWERTY navigation, case/symbol layers, TAG/import integration | All 64 symbols reachable; existing codes/validation preserved |
| P7 messenger | Shared dispatch, typed parser wiring, bubbles/bottom anchor/modes | Both modes preserve same gates/memory/reward rules |
| P8 remaining routes | Readers/credits/gallery and shared pause/help compatibility | No stranded old chrome or gameplay resource regression |
| P9 release gate | Docs, meaningful tests, memory/perf checks, clean commit, numbered image | User boots image; findings logged; no agent emulator launch |

Artwork and design proofs may proceed ahead of code when independent. Dependency order remains: registry before page art integration, keyboard before typed messenger. Do not create a new approval request for each reversible authorized step. Record unresolved content/behavior decisions clearly when evidence actually missing.

## 13. Verification plan

Planning change runs no game tests. Implementation checks below are required evidence, not claims already passed.

- Host screenshots through real menu renderer: all inventory pages; every VIDEO tab; creation/locked/import/error/full-roster states; longest real labels; missing fonts/art fallback.
- Geometry assertions: text inside intended bounds, focused control visible, correct clip ownership, no portrait over labels, readable native size; 4:3/16:10/16:9 and live wide-test path.
- Keyboard reachability: each of 64 symbols by controller, all action keys, case preservation, limits, deletion, empty/clear behavior, repeat edge, cancellation/draft retention, physical keyboard equivalent.
- TAG: positions, lengths, banned/reserved names, last valid value restoration, save/load identity.
- Friend ID: known codec vectors, CRC rejection, duplicates, full import slots, send-home confirmation, eighth-symbol transition, unchanged format.
- Messenger: phrase examples, unknown match, ambiguous entity, locked target, romance gate, imported bot support, max-length text, trust cap and repeat topics, buffer boundaries, log capacity, bottom alignment and scrollback.
- Input: standard controller, supported alternate schemes and keyboard; prompts reflect active mapping; no Xbox button names in standard controller view.
- Resource: repeated page cycles and level return, partial-load failure, font/image absence, peak main RAM/VRAM, no leaked page assets, no new frame stalls from redraw.
- Visual prohibited-mark audit: title/compact logo/background/controller/icon exports and every composed proof.
- Real target boot by user only. Record image name/hash, screen shape, menu responsiveness, readability and memory/performance results in appropriate validation docs and PERF_NOTES.

## 14. Documentation and release discipline

Update MENU_LAYOUT for geometry, tokens, images and input; ASSETS for manifest/export/lifetime; CONTROLS for keyboard and messenger actions; OUTPOST plan/share-code docs for new entry modes and unchanged codec; relevant chat documentation for typed route.

If video settings/defaults/quality effects change at all, update menu note and GAME_GUIDE Video settings in same change, plus CONTROLS when affected. Visual-only redesign does not authorize value changes. README stays short.

No deletion of old source art or untracked files. No overwrite of existing untracked assets without user permission. Preserve dirty tracked work before edits. Generated build steps may rewrite their own authorized outputs only. No local machine paths in committed content.

Version stays user-controlled. Every produced image clean committed tree, numbered through build_number.py and BUILDS flow; no dev filenames, no reused image number. Agent never boots emulator. If any map asset rebuild becomes necessary, use Numba-enabled Python, run all maps simultaneously, stage disc after all jobs finish.

## 15. Completion checklist

- [ ] All page/auxiliary routes have native proof screenshot and state coverage.
- [ ] Large/compact project marks, UNSC, backgrounds, banners, controller art, silhouettes, portraits and icons independently replaceable.
- [ ] No forbidden logo anywhere in delivered theme assets or composed screens.
- [ ] Contents reflect actual game data; no invented reference features retained.
- [ ] Real QWERTY layout; all 64 Friend ID symbols reachable without case corruption.
- [ ] TAG editor greyed by policy and validated by existing callsign rules.
- [ ] QUICK CHAT / TYPE MESSAGE share one correctly gated reply flow.
- [ ] Thread bottom anchored; player right blue/white, bot left grey/black.
- [ ] Existing settings, saves, launch paths, music and return behavior preserved.
- [ ] Measured memory/performance fit and missing-asset recovery documented.
- [ ] Docs updated; clean numbered image produced when implementation ready; user boot results recorded.
