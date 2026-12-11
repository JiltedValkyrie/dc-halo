#include "save_world.h"
#include <string.h>
#include "dce_mem.h"

_Static_assert(SAVE_MAX_VEHICLES == VEHICLE_MAX, "the save keeps one row per table slot");
_Static_assert(SAVE_MAX_RIDERS == VEHICLE_MAX_SEATS, "the save keeps every seat");
_Static_assert(SAVE_MAX_BOARD == VEHICLE_BOARD_MAX, "the save keeps every boarding walk");
_Static_assert(SAVE_VEH_DAMAGED == VEH_F_DAMAGED && SAVE_VEH_FLY_LIST == VEH_F_FLY_LIST, "CE fidelity F: the save's conditional vehicle fields follow the table's flag bits");

void save_world_capture_devices(save_t *s, const devices_t *now, const devices_t *scenario) {
    s->device_count = s->group_count = 0;
    for (unsigned k = 0; k < DEVICE_NAMES && k < SAVE_MAX_DEVICES; k++) {
        const device_t *a = &now->dev[k], *b = &scenario->dev[k];
        if (a->position == b->position && a->power == b->power && a->mflags == b->mflags) continue;
        s->devices[s->device_count++] = (save_device_t){ (uint16_t)k, a->position, a->power, a->mflags };
    }
    for (unsigned k = 0; k < now->group_count && k < scenario->group_count && k < SAVE_MAX_GROUPS; k++) {
        if (now->groups[k].value == scenario->groups[k].value && now->groups[k].flags == scenario->groups[k].flags) continue;
        s->groups[s->group_count++] = (save_group_t){ (uint16_t)k, now->groups[k].value, now->groups[k].flags };
    }
}

void save_world_apply_devices(devices_t *d, const save_t *s) {
    for (unsigned k = 0; k < s->group_count; k++)
        if (s->groups[k].index < d->group_count) { d->groups[s->groups[k].index].value = s->groups[k].value; d->groups[s->groups[k].index].flags = s->groups[k].flags; }
    for (unsigned k = 0; k < s->device_count; k++) {
        if (s->devices[k].name >= DEVICE_NAMES) continue;
        device_t *dev = &d->dev[s->devices[k].name];
        dev->position = s->devices[k].position; dev->power = s->devices[k].power; dev->mflags = s->devices[k].mflags;
        dev->position_velocity = dev->power_velocity = 0.0f; dev->changed = 1;
    }
}

void save_world_capture_vehicles(save_t *s, const vehicles_t *vs, const int32_t *spawn_of_slot, unsigned slots) {
    s->vehicle_count = 0; s->board_count = 0;
    uint8_t kept[VEHICLE_MAX] = { 0 };
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs->v[i];
        if (!v->created) continue;
        kept[i] = 1;
        save_vehicle_t *o = &s->vehicles[s->vehicle_count++];
        dce_memset(o, 0, sizeof(*o));
        o->slot = (uint8_t)i; o->placement = v->placement; o->type = v->type;
        dce_memcpy(o->com, v->com, 12); dce_memcpy(o->forward, v->forward, 12); dce_memcpy(o->up, v->up, 12); dce_memcpy(o->vel, v->vel, 12);
        o->flags = v->flags; o->serial = v->serial;
        o->enterable = v->enterable; o->parent = v->parent; o->parent_seat = v->parent_seat < 0 ? 0xffu : (uint8_t)v->parent_seat;
        o->door_state = v->door_state; o->door_tick = v->door_tick;
        o->pilot = v->pilot; o->pilot_seat = v->pilot_seat;
        o->body = v->body; o->fly_list = v->fly_list; o->fly_atom = v->fly_atom; o->fly_radius = v->fly_radius;   /* CE fidelity F: written by their flag bits */
        if (v->path_state == VEH_PATH_PLAY) {
            o->path_state = v->path_state; o->path_mode = v->path_mode; o->path_index = v->path_index; o->path_tick = v->path_tick; o->path_key = v->path_key;
            dce_memcpy(o->path_kpos, v->path_kpos, 12); dce_memcpy(o->path_off, v->path_off, 12);
        }
        for (int seat = 0; seat < VEHICLE_MAX_SEATS; seat++) {
            const uint8_t kind = v->rider[seat];
            unsigned ref = 0;
            if (kind == 1) {   /* the player: seated again after the load (game_state_revert); one that is already climbing out (his exit clip runs) is let go */
                if (v->seat_phase != VEHICLE_PHASE_SEATED && v->seat_phase != VEHICLE_PHASE_ENTERING) continue;
                o->riders[o->rider_count++] = (save_rider_t){ (uint8_t)seat, 1, 1 };
                if (v->driver == 0) o->driver_seat = (uint8_t)(seat + 1);
                if (v->gunner == 0) o->gunner_seat = (uint8_t)(seat + 1);
                continue;
            }
            if (kind == 2) {
                ref = v->rider_spawn[seat];   /* spawn id + 1 */
                if (!ref && v->rider_actor[seat] && v->rider_actor[seat] <= slots && spawn_of_slot && spawn_of_slot[v->rider_actor[seat] - 1] >= 0)
                    ref = (unsigned)spawn_of_slot[v->rider_actor[seat] - 1] + 1u;
            } else if (kind == 3) ref = v->rider_actor[seat];   /* the cargo vehicle's slot + 1 */
            if (!ref) continue;   /* the player (1) rides no more; a unit with no spawn id cannot be found again */
            o->riders[o->rider_count++] = (save_rider_t){ (uint8_t)seat, kind, (uint16_t)ref };
            if (kind == 2 && v->driver_seat == seat + 1) o->driver_seat = v->driver_seat;
            if (kind == 2 && v->gunner_seat == seat + 1) o->gunner_seat = v->gunner_seat;
        }
    }
    /* the marines still walking to a seat of a vehicle that is in the table (vehicle_board_step runs on after the load; the stuck timers start over) */
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) {
        const vehicle_board_t *e = &vs->board[r];
        if (!e->spawn || e->vehicle < 0 || e->vehicle >= VEHICLE_MAX || !kept[e->vehicle] || e->seat < 0 || e->seat >= VEHICLE_MAX_SEATS) continue;
        if (e->impromptu) continue;   /* 9c P3: an impromptu walk (no script waits on it) would come back as a scripted one, without its distance rule; the file has no field for it */
        s->board[s->board_count++] = (save_board_t){ e->spawn, (uint8_t)e->vehicle, (uint8_t)e->seat };
    }
}

int save_world_apply_vehicles(vehicles_t *vs, const save_t *s, const vehicle_defs_t *defs) {
    int restored = 0;
    vehicles_init(vs);
    for (unsigned n = 0; n < s->vehicle_count && n < SAVE_MAX_VEHICLES; n++) {
        const save_vehicle_t *o = &s->vehicles[n];
        if (o->slot >= VEHICLE_MAX || o->placement >= defs->placement_count || o->type >= defs->type_count || defs->placements[o->placement].type != o->type) continue;
        vehicle_t *v = &vs->v[o->slot];
        dce_memset(v, 0, sizeof(*v));
        dce_memcpy(v->com, o->com, 12); dce_memcpy(v->forward, o->forward, 12); dce_memcpy(v->up, o->up, 12); dce_memcpy(v->vel, o->vel, 12);
        v->type = o->type; v->placement = o->placement; v->flags = o->flags; v->serial = o->serial;
        v->created = 1; v->enterable = o->enterable != 0; v->driver = -1; v->gunner = -1;
        v->parent = o->parent; v->parent_seat = o->parent_seat == 0xffu ? -1 : (int8_t)o->parent_seat;
        v->door_state = o->door_state <= VEH_DOOR_CLOSING ? o->door_state : VEH_DOOR_IDLE; v->door_tick = o->door_tick;
        v->door_prev = v->door_state; v->door_prev_tick = v->door_tick;   /* the blend from the previous state is over */
        v->pilot = o->pilot <= VEH_PILOT_LOST ? o->pilot : VEH_PILOT_NONE; v->pilot_seat = o->pilot_seat;
        v->body = (o->flags & VEH_F_DAMAGED) ? o->body : 1.0f;   /* CE fidelity F */
        v->fly_list = -1; v->fly_pos = -1;
        if ((o->flags & VEH_F_FLY_LIST) && o->fly_list >= 0) { v->fly_list = o->fly_list; v->fly_atom = o->fly_atom; v->fly_radius = o->fly_radius; }
        else v->flags &= ~VEH_F_FLY_LIST;                 /* the fighter's AI state otherwise starts over (fly_mode NONE: it chooses again), as every unit's AI does */
        if (o->path_state == VEH_PATH_PLAY && o->path_index && o->path_index <= defs->path_count) {   /* a row of this build's vehpaths.bin, else the ship stands where it was */
            v->path_state = VEH_PATH_PLAY; v->path_mode = o->path_mode; v->path_index = o->path_index; v->path_tick = o->path_tick; v->path_key = o->path_key;
            dce_memcpy(v->path_kpos, o->path_kpos, 12); dce_memcpy(v->path_off, o->path_off, 12);
        }
        if (o->serial > vs->serial_next) vs->serial_next = o->serial;
        const unsigned seats = defs->types[v->type].seat_count;
        for (unsigned k = 0; k < o->rider_count; k++) {
            const save_rider_t *r = &o->riders[k];
            if (r->seat >= VEHICLE_MAX_SEATS || r->seat >= seats || v->rider[r->seat]) continue;
            if (r->kind == 1) {   /* the player: the first such row of the table seats him (vehicle_checkpoint_apply binds it); a second would be two bodies */
                int taken = 0;
                for (int q = 0; q < VEHICLE_MAX && !taken; q++) taken = vehicle_player_seat(&vs->v[q]) >= 0;
                if (taken) continue;
                v->rider[r->seat] = 1;
                if (o->driver_seat == r->seat + 1) v->driver = 0;
                if (o->gunner_seat == r->seat + 1) v->gunner = 0;
                continue;
            }
            v->rider[r->seat] = r->kind;
            if (r->kind == 2) {
                v->rider_spawn[r->seat] = r->ref;   /* reserved: vehicle_ride_bind finds the actor, or frees the seat of a unit that is gone */
                if (o->driver_seat == r->seat + 1) { v->driver = VEHICLE_RESERVED_SLOT; v->driver_seat = o->driver_seat; }
                if (o->gunner_seat == r->seat + 1) { v->gunner = VEHICLE_RESERVED_SLOT; v->gunner_seat = o->gunner_seat; }
            } else v->rider_actor[r->seat] = (uint8_t)r->ref;
        }
        restored++;
    }
    /* cargo links hold only when both ends are there and agree (unit_exit_seat_end is the other way out) */
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (!v->created) continue;
        if (v->parent) {
            const int p = (int)v->parent - 1;
            const int ok = p >= 0 && p < VEHICLE_MAX && vs->v[p].created && v->parent_seat >= 0 && v->parent_seat < VEHICLE_MAX_SEATS &&
                           vs->v[p].rider[v->parent_seat] == 3 && vs->v[p].rider_actor[v->parent_seat] == i + 1;
            if (!ok) { v->parent = 0; v->parent_seat = -1; }
        }
        for (int k = 0; k < VEHICLE_MAX_SEATS; k++) {
            if (v->rider[k] != 3) continue;
            const int c = (int)v->rider_actor[k] - 1;
            if (c < 0 || c >= VEHICLE_MAX || !vs->v[c].created || vs->v[c].parent != i + 1 || vs->v[c].parent_seat != k) { v->rider[k] = 0; v->rider_actor[k] = 0; }
        }
    }
    /* the walks to a seat: only to a vehicle that came back, to a seat nobody holds, one row per unit (the unit may be gone: vehicle_board_step ends the row when it is) */
    for (unsigned n = 0, rows = 0; n < s->board_count && n < SAVE_MAX_BOARD && rows < VEHICLE_BOARD_MAX; n++) {
        const save_board_t *b = &s->board[n];
        if (!b->spawn || b->vehicle >= VEHICLE_MAX || b->seat >= VEHICLE_MAX_SEATS || !vs->v[b->vehicle].created || vs->v[b->vehicle].rider[b->seat] ||
            b->seat >= defs->types[vs->v[b->vehicle].type].seat_count || vehicle_board_find(vs, (unsigned)b->spawn - 1u) >= 0) continue;
        vs->board[rows++] = (vehicle_board_t){ .spawn = b->spawn, .vehicle = (int8_t)b->vehicle, .seat = (int8_t)b->seat };
    }
    return restored;
}

int save_world_player_seat(const vehicles_t *vs, int *slot, int *seat) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        if (!vs->v[i].created) continue;
        const int s = vehicle_player_seat(&vs->v[i]);
        if (s < 0) continue;
        if (slot) *slot = i;
        if (seat) *seat = s;
        return 1;
    }
    return 0;
}
