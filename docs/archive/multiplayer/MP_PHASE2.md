# MP phase 2 (her orders, 2026-11-03): all maps, 1:1 modes + settings, provisional LAN

Rule: OpenCE bible (cite path), departure = tracker row + reason, RAM/VRAM/AICA numbers before code, a10/F78/F82 frozen, no bake/image without her go, Lead commits by file list after Parity PASS. P0/P1 fixes in MP_USER_NOTES_1.md stay first for the MP agent; phase 2 runs in other lanes meanwhile.

## 1. Port all MP maps (her order)
Scope: every multiplayer map of the Xbox CE retail game on her ISO (list comes from the data, Scholar inventories it), plus the Halo 2 maps we already have (Midship, Lockout, H2B war games set: Scholar lists which ones are MP-capable and what exists in assets_build/h2 / export/h2/maps).
- Scholar: inventory (map name, scenario, CE or H2, player count, size in MB, vehicles, notes) -> docs/archive/multiplayer/MP_MAP_INVENTORY.md.
- Junior (dc-halo-junior--tinker [872f93]): bake each map through the MP pipeline (tools/assets/mp_maps.py, export_netgame*.py, mp_nav_bake.py, build_map MP set; H2 maps via stage_h2_arena / stage_mp_hosted), per-map numbers: map.bin MB, bitmaps/models VRAM, mpnav nodes (<= 512), items, vehicles, bake time. No code beyond mp_maps rows; Senior reviews anything else. One map at a time first (small map first), then batch with BAKE_WIDTH as before.
- Disc budget (Lead, corrected 2026-11-03 by Junior): the "17.3 % free" of stage_discs --sizes is PADDING (every small disc is padded to 333,000 sectors). Real: disc 3 with BG + HEH + Midship = 106,102 sectors (207 MiB), 286,748 free to the 392,850 release limit. All 16 MP maps (13 CE + Midship, Lockout, Ivory Tower) fit ONE CD-R Disc 3 (~204,400 sectors est, 188k free); no Disc 4. Single image / GDemu has no limit. Details: MP_DISC_SPLIT.md.
- Hosted H2 maps: MIDSHIP pattern (host folder + .h2bm); say heap/VRAM per map.

## 2. 1:1 modes and settings (her order)
- Parity: OpenCE game_engine*.c: every game type (Slayer, King of the Hill, Oddball, Race, Capture the Flag, and their team versions), every variant option (score / time limit, respawn times, friendly fire, shields, weapon set, vehicle set, ...), the game-type list on Xbox retail, the setup UI (ui_widget_game_data_input_functions.c). Output docs/archive/multiplayer/MP_MODES_PARITY.md: modes x ported / not / departure, settings x ported / not, per-mode scoring + HUD + objective objects (flags, hill, ball, race checkpoints), cites. Update tracker rows F15.*.
- Scholar: what Xbox retail actually offered (the default variants shipped, names, settings players expect) = the menu content; no code.
- Then Lead slices the code per mode (new MP agent lane or the MP agent after P0), Senior reviews engine code, Parity reviews cites.

## 3. Provisional networking (LAN, two Flycast instances)
Goal: 1-on-1 on a SMALL map, two Flycasts exchanging state over serial or BBA on one PC; Parity controls one instance, a second session the other, reports back.
- Spike first, no game code: Junior (dc-halo-junior--tinker [391086]) feasibility report docs/archive/multiplayer/NETPLAY_SPIKE.md: (a) can two Flycast instances run side by side with separate config/data dirs (command line only, her emu.cfg untouched, no config left behind) and talk: BBA (what virtual network on Windows: TAP/loopback/PCAP) vs serial (pipe/TCP socket coder cable), what Flycast really supports today; (b) KOS side: BBA driver + net stack present in third_party/KallistiOS (what library, resident KB), or raw serial/scif at 115200 (1 KB = 94 ms, bandwidth too low?) vs BBA; (c) message budget: players 2, position/yaw/aim/fire/health at 30 Hz, bytes per tick; (d) OpenCE replication model for reference (Parity: network_*.c modules, what is authoritative, what is replicated, prediction): cites; (e) RAM/VRAM numbers for the net code in the MP ELF only (campaign ELF untouched, hop route).
- Control problem: sessions cannot press buttons in Flycast. Plan: a PARITYTEST-only input script / autoplay hook (extends Parity's AUTOPLAY spec: steps with pad input per tick for walk / turn / aim / fire / menu) so Parity and the second session AUTHOR scripts and read the serial logs, no desktop injection. Gate PARITY_AUTOPLAY, release images byte-identical. Needs her go to build an image. Spec update: Parity.
- Small map for the test: Scholar + Junior pick from the inventory (smallest CE MP map, likely Chill Out / Rat Race / Prisoner class, or Midship): number of nav nodes + MB.
- Design after the spike: Lead rules (lockstep vs host-authoritative; host = player 1 runs the full match, client sends input, receives state snapshots = the simplest). Departure from OpenCE network model = tracker row.

## Order
1. P0 fixes (MP agent, running). 2. Inventory (Scholar) + modes parity doc (Parity) + net spike (Junior [391086]): all docs, parallel, now. 3. Map bakes (Junior [872f93]) after the inventory, one small map first. 4. Lead rules on code slices; her go for each bake window and image.
