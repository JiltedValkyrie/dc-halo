# Mid-mission BSP-switch heap fragmentation (open item, 2026-10-29)

hardware boot of image b10 found a50, c20 and d20 refusing to load with "LOAD FAILED: ... no contiguous block for the BSP" even though 11.6 MB of total free RAM
remained (the serial capture: `d20_start.dcb` needed 2,489,600 B contiguous, the largest hole was 2,336 KB). The cause was level_campaign's own small/medium
persistent allocations (door_collision_load's and objcoll_load_features' bipmove caches, scripted_objects_load, controls_load, vehicle_defs_load,
spawn_tables_reserve, ai_reset) landing in the heap **before** load_assets' single `memalign(32, n)` for the BSP, so they could split the one hole the BSP
needed. The fix (src/level.c, `campaign_bsp_placeholder_reserve` / `_free`): hold a placeholder at least as large as the biggest `.dcb` this map has, before
any of those small tables run, then free it immediately before the first `level_view` of the map (and before the dialogue index / in-engine cutscene loads
that can also run first) -- the small tables land outside the held block, and the real BSP allocation then takes the freed hole. `player_body_fits` was also
switched from `sys_free_ram()` (mallinfo's *total* free bytes) to `heap_probe_largest` (the real largest hole, already used for the HEAPFRAG diagnostic line),
so a vehicle map's Chief-visibility check is honest even though this change cannot by itself create the hole the body needs.

**This placeholder only covers the FIRST BSP load of a map.** It is reserved once, at the top of `level_campaign`'s fresh-start branch, and freed once, right
before the dialogue/cutscene/`level_view` sequence begins. A **mid-mission BSP switch** (the campaign script's `CAMP_BSP` event, `level_campaign`'s
`for(;;)` loop `continue`s back to `level_view` for the new BSP, `level.c:27465`/`27731`) does **not** go through the placeholder again: by the time a switch
happens, `door_collision_load` and the rest already ran once at map load and are not re-loaded per BSP (they are per-MAP data). The switch's own
`unload_assets`/`unload_models` frees the OLD BSP's block, and `load_assets` then tries to `memalign` the NEW BSP's block into whatever the heap looks like
after however long the player has been in the previous BSP -- actor spawns and deaths (the corpse pool), projectile pools, pickups, cutscene actors, HUD
state, and the render buffers' own grow/shrink cycle (`render_buffers_alloc`, which frees the held buffers and asks for the whole new size, the comment at
`render_buffer_missing()` already notes a fragmented heap "may not give from the freed pieces"). None of this is measured today.

**Open, not designed.** What is known: the BSP-switch failure would show the same "LOAD FAILED: ... no contiguous block for the BSP" line mid-mission,
on whichever BSP the switch targets, not at the first load. What is not known: how fragmented the heap actually gets after a real play session (this needs a
boot with `HEAPFRAG`/`heap_frag_row` read at or just before a scripted BSP switch, on the maps with the most actor/projectile churn between switches -- a50's
hangar/control transitions and c40/d40's larger maps are the likely stress cases, since they are also the tightest by `campaign_floor.py`'s per-BSP floor).

**Options, not chosen:**
- **The same placeholder pattern, repeated per switch.** `level_campaign`'s loop already knows `loading_bsp` before it calls `level_view`; a placeholder for
  the TARGET BSP's size could be reserved as soon as the `CAMP_BSP` event is read (before whatever the current BSP's `unload_assets` frees runs), freed right
  before `level_view`. Cost: another `.dcb` `stat`+`memalign`+`free` per switch (cheap), but only helps if something ELSE isn't also fragmenting the heap
  between switches (actor/projectile/corpse pools are fixed-size arrays in `gameplay_t`, not malloc'd per spawn, so they likely do not fragment this way --
  not verified here).
- **Compact or trim the arena at the switch.** `unload_assets`/`unload_models` already frees the old BSP's models/graphs; whether newlib's malloc coalesces
  that into one hole before the new BSP's allocation, or whether other small allocations (dialogue lines, scripted camera state, cinematic actors) interleave
  with the free and re-split it, is not traced here.
- **Measure first, fix second.** Add a `HEAPFRAG` row (reusing `heap_frag_row`) right after a `CAMP_BSP` event is read, before `level_view` runs, so a boot on
  a stress map shows the real largest-hole number at every switch; only then decide whether the placeholder pattern above is needed there too, or whether the
  switch case turns out to be fine in practice (the first load being the only tight one, since nothing has been freed yet to coalesce).

Not blocking the item 1/2 boot-test fixes (the first-load placeholder and the `player_body_fits` probe); flagging so a later session does not assume the
heap-fragmentation class of bug is fully closed by them.
