# Cross-play vehicles: plan (lane xp-vehicles-20261110)

Goal: in a native cross-play match (OpenCE host, network v42 or v41), a broadband Dreamcast sees, enters, drives, rides and guns vehicles, so Blood Gulch games with vehicles can be joined. Modem behaviour and wire bytes don't change.

Branch: `feature/xp-vehicles-20261110`, from `7b9b12a4` (feature/crossplay-short-slayer-20261109). Switch: `XP_VEHICLES` (make variable, default 0). It compiles to `DCE_XP_VEHICLES`, and every phase lands behind it.

OpenCE source citations are relative to the server fork's `port/linux/game/` (lamb2k/opence-dce-server, `dce-modem-xp`), and DC citations are relative to `src/`.

## 1. What the host sends for vehicles

| Fact | v41 (legacy kinds) | v42 (compact) | Client today |
|---|---|---|---|
| Vehicle made / deleted (reliable) | kind 5 OBJECTS, `distributed_object_change` (132 B: object index, definition = vehi tag, position, forward, up, velocities) | kind 96 compact objects, rebuilt into the same record | `opence_world.c` classifies `vehi` defs as `OPENCE_WORLD_VEHICLE`, but `level.c` `mp_native_create` returns 0 for them: the fact is dropped soft (check 6) and the id is kept as a dropped placeholder |
| Where it is, every tick near a player (unreliable) | kind 6 OBJECT_STATES, `distributed_object_state` (44 B: position, forward/up/velocity/angular as 16-bit parts, flags at_rest / dead / predicted, time) | kind 100 compact object-state chains, rebuilt as kind 6 | placeholder: states are skipped (`b->dropped`) |
| Who rides where | kind 2 UNITS: the RIDING part (vehicle object id s32 + seat s16) on an alive unit; no PLACED pose while seated (`network_distributed.c:1875-1879`, `:1946-1949`) | kind 99 compact units, rebuilt as kind 2 | `opence_player_state.c:115` refuses the RIDING part (`OPENCE_PLAYER_UNSUPPORTED`): every unit state of a seated player is dropped soft, and 200 in a row end the match |
| The seat change | none: the client compares and calls `network_objects_set_seat` (`network_distributed.c:2670-2690`, then `network_objects_set_seat`, `network_objects.c:3273`); its own player keeps its seat until the disagreement lasts longer than max(`SEAT_DISAGREEMENT_TICKS`, own round trip + slack) | same | not applied |
| Rider's weapons | kind 4 INVENTORIES (a vehicle is a unit: its gun is in its inventory) | same | `opence_weapons` ignores non-player units |
| Host's ack of a client's driving | kind 6 state with `_distributed_object_predicted_bit` and `time` = the client tick the host has it at (`network_objects.c:262-266`, `:296-306`) | compact state | n/a |

The objects are the host's, at the same datum index on every machine (`network_objects.c:6-21`). A client places a map's vehicles at load like the host does, and the host's create then "finds them already there". Our client doesn't place native objects locally, so it builds them from the create fact, the same way it already builds weapons and equipment.

## 2. What the client sends

- **Enter, exit and swap:** nothing new. The action button is already in kind 14 INPUTS (`opence_control.c`). The host runs the press (`players.c` player_handle_action -> unit_enter_seat) and answers with the RIDING part. The DC must NOT seat itself: same rule as the DC-to-DC guest (`level.c:30951`, F-NET-VEH-SEATS).
- **Driving, host-driven:** nothing new either. Kind 14 already carries `throttle[2]` (forward/back, strafe) and yaw/pitch (`opence_control.c:66-71`), and the host's unit_control drives the vehicle from them. That costs a round trip of input lag.
- **Driving, predicted (P3b):** kind 12 VEHICLE_PREDICTION, client to host, unreliable: one 44-byte `distributed_object_state` per own vehicle every `OWN_VEHICLE_PERIOD_TICKS` = 3 (`network_objects.c:159`, `:675`). The host accepts it within the tolerances in `network_objects_apply_vehicle_predictions` (`:1960-2100`) and acks with the predicted bit. NOTE: `opence_distributed.c:162` has kind 12's stride as 8; native is `sizeof(struct distributed_object_state)` = 44. Fix that before sending.
- **Own biped prediction while seated:** the host ignores it (`network_distributed.c:2171-2172`, `:2733-2734`). The client should stop sending it.
- **Gunner:** the trigger in kind 14 fires the host's turret. Turret hits are reported like any of its player's hits (kind 11 HITS, the client's own player as the owner; `network_damage.c`). Its projectiles and effects are local presentation.

## 3. What the DC engine already has (reused, not rewritten)

- `vehicle.c` / `vehicle.h`: the Warthog / Ghost / Scorpion solvers, seats, markers, enter/exit clips and rider draw (`vehicle_enter_actor`, `vehicle_player_enter`, `vehicle_actor_leave`), turrets (`vehweapon_aim`).
- `level.c` DC-to-DC guest path, F-NET-VEH-GUEST / SEATS / DRIVE / COMBAT: `mp_level_vehicles_guest` and `mp_level_vehicles_apply` (`level.c:42296-42420`). They do exactly the cross-play client's job for the custom v7 protocol:
  - host poses are eased with `mp_nv_smooth`;
  - seats are stepped with `mp_nv_seat_step`, leave before enter;
  - only the own vehicle runs the solver;
  - turrets are cosmetic.

  The cross-play binding feeds the same machinery from OpenCE facts in place of the SNAP trailer.
- `vehicles.bin` per map (`vehicle_defs_load`). It is NOT loaded in a native match today (`level.c:43594` `if (!native_probe)`): P1 loads it.

## 4. Cost estimate (to be measured on the SH-4 link; host numbers are estimates)

- **RAM:**
  - `vehicles.bin` for Blood Gulch: about 20-40 KB, the same blob DC-to-DC loads.
  - Vehicle models and textures: the same as a DC-to-DC Blood Gulch match with the Default set (F-NET-VEH-ALL measured that path).
  - New binding state: per vehicle slot, a native id, a generation and an `mp_nv_track_t` (56 B) = 36 x 64 B, about 2.3 KB in `mp_native_t`, under its 96 KB ceiling.
- **CPU:** no solver for vehicles other than the own one (as the DC-to-DC guest), plus the easing (`mp_nv_smooth`). The own vehicle's solver runs only in P3b.
- **Wire:** downlink is the host's choice: more kind 6 / 100 states when vehicles move. Uplink is +44 B every 3 ticks while driving (P3b only).

## 5. Phases (each landable behind `XP_VEHICLES`, default 0)

| Phase | Player-visible result | Work | Gate |
|---|---|---|---|
| P1 see | Vehicles appear at the host's spots and move as the host moves them (another player drives, or a vehicle is pushed or blown up); riders show in their seats | Admission takes `OPENCE_CAP_VEHICLES` when the switch is on; `vehicles.bin` loads in a native match; `mp_native_create/change/state/destroy` gain a vehicle branch (placement chosen by vehi tag and nearest spot); the unit state accepts the RIDING part (no pose while seated); remote riders are seated/unseated from it; a per-frame native vehicle step (easing) | host tests: binding pick, create/delete/state, RIDING accepted, seat steps; Flycast: join a private Blood Gulch server with vehicles, count vehicles built, no soft-drop run |
| P2 ride | The DC player enters any seat with the action button and rides as a passenger; exit works | Enter/exit gated to the host (no local seat); own seat from RIDING (leave, then enter); own biped prediction stops while seated; camera and HUD come from the existing seat code | host tests: own seat steps; Flycast: action next to a hog, seated, exit |
| P3 drive | The DC player drives | P3a host-driven: seated driver sends throttle/yaw already, own vehicle drawn from host states (round-trip lag). P3b predicted: own solver plus kind 12 every 3 ticks, correction from the predicted-bit ack (as `mp_nv_own_correct`) | host tests: kind 12 encoder (44 B), correction; Flycast: drive a lap, host log shows predictions taken |
| P4 gun | Turret aim and fire; hits count | Turret aim from own facing; trigger to the host; turret hit reports as own-player hits; gun heat from the inventory | host tests: hit report owner; Flycast: kill a target from the turret |
| P5 deaths | Vehicle destroyed / respawned per the host | dead flag -> wreck (`VEH_F_DEAD`), delete/create on respawn already covered by P1 | Flycast: blow up a hog, it respawns |

Modem: `crossplay_modem_judge` keeps refusing vehicles (unchanged). Only measured headroom would change that.

## 6. Test setup

The test server is a private, unlisted OpenCE dedicated server (no public listing, own identity, own port) on Blood Gulch with vehicles on. Flycast BBA joins it through a pinned invite on a test disc. Flycast numbers are modelled, not console timing.
