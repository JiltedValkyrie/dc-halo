# Bug index

Tester reports and open bug analyses. One row per item. Detail files agent-only, in docs/archive/bug/ (link in last column).

| ID | Name | Short description | Status | Date | Detail |
|---|---|---|---|---|---|
| BUG-01 | Mid-mission BSP-switch heap fragmentation (open item, 2026-10-29) | Mid-mission BSP-switch heap fragmentation (open) | LIVING | 2026-10-30 | [BSP_SWITCH_FRAGMENTATION.md](../archive/bug/BSP_SWITCH_FRAGMENTATION.md) |
| BUG-02 | HUD messages on real hardware (dc-halo-40, 2026-10-23) | HUD text missing on real hardware (tester report b97), open | LIVING | 2026-10-23 | [HUD_MESSAGES_HARDWARE.md](../archive/bug/HUD_MESSAGES_HARDWARE.md) |
| BUG-03 | Sniper trail and a30 Marine graph repair | Sniper trail and a30 marine graph fix (not booted) | LIVING | 2026-10-28 | [SNIPER_MARINE_FIX.md](../archive/bug/SNIPER_MARINE_FIX.md) |
| BUG-04 | TODO from her boot test, 2026-10-29 (b30 Silent Cartographer, b40 Two Betrayals) | Her b10 boot TODO, NOT STARTED; a test reads it | LIVING | 2026-10-30 | [TODO_BOOT_2026_10_29.md](../archive/bug/TODO_BOOT_2026_10_29.md) |
| BUG-05 | Warthog chain gun: the tube chambers drawn inside out (analysis, parity side) | Warthog chain gun chambers drawn inside out; analysis | LIVING | 2026-10-30 | [WARTHOG_TURRET_CHAMBERS.md](../archive/bug/WARTHOG_TURRET_CHAMBERS.md) |
| BUG-06 | Far scenery handoff correction (2026-10-28) | 2026-10-28 handoff for a bug already fixed in src | SUPERSEDED | 2026-10-28 | [XFAR_HANDOFF.md](../archive/bug/XFAR_HANDOFF.md) |
| BUG-07 | docs/bugreports/ | Tester bug report PDF (kept in git, untouched) | LIVING | 2026-10-28 | [bugreports/](../bugreports/) |
| BUG-08 | Known issue: online vehicles not proven | Online vehicles are in the build but not proven. Proven on Flycast only, offline match against 1 bot on Blood Gulch: 2 Warthogs of the map's 8 vehicle spots appear in Slayer, a player takes the driver seat from a real seat offer, and the D-pad LEFT exit prompt shows. Not proven: anything between two consoles or two emulators on this build, so entering as driver on both sides, driving smoothness, seats, exit, flip and destroy are all untested. No console run. Dial-up compatibility mode is calculated only, with no modem run. Only Blood Gulch was built and run; Sidewinder has the data rule but was not run. Other match maps draw no vehicle. Known bug, cause not found: in a paired match the other player cannot be seen, on foot or seated in the same Warthog (F-NET-REMOTE-BODY). Known gaps: F-NET-VEH-FOLLOWUP. | OPEN | 2026-11-05 | [FEATURE_GAPS.md](../plans/FEATURE_GAPS.md) F-NET-VEHICLES |
| BUG-09 | Triage of the open needs-boot issues #282-#305 | Per issue: commit, pinning test and verdict (read-only check, nothing boot-proven) | DONE | 2026-11-13 | [TRIAGE_282_305.md](../archive/bug/TRIAGE_282_305.md) |
