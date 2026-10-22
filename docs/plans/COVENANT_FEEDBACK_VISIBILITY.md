# Covenant feedback / enemy visibility — 2026-10-21

## Source trace and findings

OpenCE root: `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`.

- `items/weapons.c`, `weapon_build_weapon_interface_state` (~1260) exports heat, age, overheated, actual magazine count. `interface/hud_weapon.c`, `render_weapon_hud` reads remaining battery. Both plasma HUD tags inherit the three-digit age counter in `ui\hud\master plasma`. Port HUD bridge discarded all three fields and assumed one magazine. Fixed; zero-magazine weapons use battery for can-fire. Empty numeric values also previously drew no digits unless leading zeros were enabled.
- `weapons.c`, `weapon_trigger_get_charged_fraction` (~1838), `weapon_export_function_values` (~1049): charge rises while charging and stays 1 while held. `objects/objects.c`, `attachments_new` -> `sound/game_sound.c`, `game_looping_sound_new` -> `sound/sound_manager.c`, `update_channel_for_looping_sound`: start then loop. Actual pistol attachment: function d, primary charged, `sound\sfx\weapons\plasma rifle\charging`: start `startcharge`, loop `charge`, no end, fade-out 0.1 s. Prior runtime explicitly skipped loop.
- `weapons.c`, `weapon_update` (~3070–3113): overheated effect begins at threshold and stops on recovery. Actual `plasma overheat` particle: additive `smoke white c generic`, lifetime 0.433333 s, fade-out 0.866667 s, twelve cells at 30 fps. First-person pistol has `vent_front/mid/rear`, `secondary trigger flare1`; rifle has `vent`. Marker position follows current graph pose through rig node mapping.
- `objects/object_lights.c`, `light_new`, `light_reconnect_to_map`, `lights_preprocess_scene`: projectile lights move with owner. Existing projectile data exports source light colour.
- `models/models.c`, `render_model` (~1046): five authored geometry slots, descending by projected diameter. Port substituted decimated low geometry for some bipeds' far mesh, then culled non-shooters at preset range. Far mesh now lowest valid authored slot, whole; cannot alias back to decimated near geometry. Live hostile actors survive distance/minimum-size gates, use far geometry beyond mesh reach, keep animation and use natural map fog. PVS, portals, frustum and wall tests remain.

## Dreamcast adaptations

- One extra AICA voice: 9 total (ambient 6, vehicles 2, held charge 1). Authored loop converted to mono ADPCM by existing converter: 13,768 bytes. Preload before ambience, included in sound-area budget. No CD reads in sound update. Stop on release/switch/death/pause/seat/teardown; resume held charge without replaying start. Immediate stop instead of authored 0.1 s fade. Existing start sound remains in weapons.bin.
- Ammo/grenade counters retain authored anchors/colour at the authored size (a 1.5x scale was tried and dropped 2026-10-21: OpenCE passes override_scale 0), with opaque colour and one-pixel black shadow (one extra quad per digit, same bitmap). Empty shows zero.
- Charge flare: one green additive existing flash sprite on posed flare marker; half-size 0.025–0.07 wu driven by source charge fraction. Not full Xbox lens-flare rendering.
- Vent: authored animated additive particle sheet, lifetime/fade; centre vent, at most 12 puffs/s in shared capped pool. Size 0.02–0.0625 wu, rise 0.12 wu/s. Reduced count/markers and approximate motion, no full source event simulation. Existing converted texture about 3.4 KB resident.
- Floor light: PARTICLES Fidelity/Xtreme only; nearest two plasma bolts within 12 wu. At most two downward BSP rays per simulation tick; floors within 1.5 wu, normal Z >= 0.65. Two 0.9 wu wide quads share the 2 KB sun glow texture (allocated on first use): eight vertices/four triangles. No world resubmission, RTT or per-world-vertex work. Floor-only; no wall/object lighting, patches can cross ledge boundaries. Near-plane crossings skip rather than stretch. Not Xbox diffuse lighting equivalence.
- Far skinning still costs CPU. Absolute TA capacity and actor residency remain limits; legitimate wall/portal occlusion and natural fog still apply. No invented lower model when source has only one. New model CRC invalidates old scripted motion-card caches for rebuilt bipeds; existing runtime mesh fallback handles them.
- New vector/dot/cross/normalization/interpolation uses SH4ZAM. No handwritten vector substitute.

## Implementation and validation order

1. Repair HUD feed, zero digits and counter contrast; test real inherited plasma HUD tags.
2. Bake/preload held charge loop, wire lifecycle, test start/hold/cancel/pause/reload/no-bank.
3. Add bounded charge/vent visuals and floor patches; retain source heat/charge gameplay.
4. Preserve authored far biped geometry, remove live-enemy range drops and shortened-fog hiding; test every preset choice.
5. Rebuild changed assets for all staged maps. Old v1 attachment banks found during FX test must be regenerated as current v2.
6. Host suite, SH4 build, dev CDI only. User boot: battery drain/zero, heat vent/recovery, hold charge >=10 s then release/swap/pause/death, plasma over slopes/ledges, stationary and firing distant enemies on every preset.

Boot/performance evidence goes in `docs/PERF_NOTES.md`. No emulator launch or main-image promotion.
