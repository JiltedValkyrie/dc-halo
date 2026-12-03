/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Included by level.c after native inventory callbacks. OpenCE899219cc:
 * network_damage.c2678-2791; network_objects.c3040-3260;
 * source/game/players.c1570; interface/hud.c743; objects/damage.c2733.
 * No separate state or allocation. Actual constructors/content remain owners. */
static uint16_t mp_native_stat_short(int value) {
    return (uint16_t)(value<0?0:value>65535?65535:value);
}
static uint8_t mp_native_stat_byte(int value) {
    return (uint8_t)(value<0?0:value>255?255:value);
}
static int mp_native_statistics(void *ctx,unsigned slot,const opence_player_statistics_t *v) {
    mp_run_t *r=ctx;
    if (slot>=r->native->world.players.count) return 0;   /* #494: not a player of this game (departed): dropped */
    mp_player_t *p=&r->match.game.p[mp_native_game_slot(r,slot)];
    /* Multiplayer kills are native statistic index0, not the sum of the
     * campaign's other categories. Complete signed wire record stays in
     * authority.player[].statistics; these are the existing HUD fields. */
    p->kills=mp_native_stat_short(v->kills[0]); p->deaths=mp_native_stat_short(v->deaths);
    p->suicides=mp_native_stat_short(v->suicides); p->betrayals=mp_native_stat_short(v->friendly_fire_kills);
    p->kills_in_a_row=mp_native_stat_byte(v->kills_in_a_row);
    p->multiple_kills=mp_native_stat_byte(v->multiple_kills); p->last_kill_tick=v->last_kill_time;
    return 1;
}
static int mp_native_rules(void *ctx,unsigned slot,const opence_slayer_player_t *v) {
    mp_run_t *r=ctx;
    if (slot>=r->native->world.players.count) return 0;   /* #494: departed: dropped */
    if (v->postgame_state<0 || v->postgame_state>3) return -1;
    /* #244 G-3: the report is up (mp_native_postgame_begin ran): a playing-state frame still in the drain is late and never touches the final scores. */
    if (r->last_tick && !v->postgame_state) return 0;
    const unsigned game_slot=(unsigned)mp_native_game_slot(r,slot);
    mp_player_t *p=&r->match.game.p[game_slot];
    const int team=r->match.game.v.teams?p->team:(int)game_slot;
    if (team<0 || team>=MP_MAX_PLAYERS) return -1;
    p->score=v->individual_score; p->speed=(float)v->speed/16384.0f;
    r->match.game.team_score[team]=v->team_score;
    r->match.game.over=v->postgame_state!=0;
    /* Latch inside this callback: the same transport poll may already have
     * the next settings record queued after this host postgame state. */
    if (r->match.game.over && r->native->ready) mp_native_postgame_begin(r);
    return 1;
}
static const opence_world_definition_t *mp_native_definition(const mp_run_t *r,int32_t id) {
    for (unsigned i=0;i<r->native->world.definitions;i++)
        if (r->native->world.definition[i].native_id==id) return &r->native->world.definition[i];
    return NULL;
}
static int mp_native_pickup(void *ctx,unsigned slot,const opence_pickup_t *v) {
    mp_run_t *r=ctx;
    if (slot>=r->native->world.players.count) return 0;   /* #494: departed: dropped */
    if (slot!=r->native->world.players.local_slot) return 1; /* native local-only presentation */
    const opence_world_definition_t *d=mp_native_definition(r,v->definition_id);
    if (!d) return -1;
    int message=-1,quantity=0; uint32_t sound=WPN_NONE;
    if (v->kind==OPENCE_PICKUP_WEAPON || v->kind==OPENCE_PICKUP_AMMUNITION) {
        if (d->kind!=OPENCE_WORLD_WEAPON) return -1;
        const int kind=weapon_kind_for_tag(d->dce_tag);
        if (kind<0 || kind>=WPN_TYPES) return -1;
        const wpn_def_t *w=weapon_def((unsigned)kind);
        message=w->pickup_message;
        if (v->kind==OPENCE_PICKUP_AMMUNITION) { message++; quantity=v->count; sound=w->pickup_sound; }
        else { zoom_level=-1; r->native->desired_zoom=-1; }
    } else {
        if (d->kind!=OPENCE_WORLD_EQUIPMENT) return -1;
        const wpn_item_t *item=NULL;
        for (unsigned i=0;i<weapon_item_count();i++) {
            const wpn_item_t *candidate=weapon_item_at(i);
            if (candidate && candidate->object_tag==d->dce_tag) { item=candidate; break; }
        }
        if (!item) return -1;
        message=item->message; quantity=1;
        if (v->kind==OPENCE_PICKUP_GRENADE) {
            const wpn_grenade_def_t *g=item->kind==WPN_ITEM_GRENADE?weapon_grenade(item->grenade_type):NULL;
            if (!g || g->equipment!=d->dce_tag) return -1;
            sound=g->pickup_sound;
        } else if (v->kind==OPENCE_PICKUP_POWERUP) {
            if (item->kind==WPN_ITEM_HEALTH) sound=pickup_snd[0];
            else if (item->kind==WPN_ITEM_SHIELD) sound=pickup_snd[1];
            else if (item->kind==WPN_ITEM_POWERUP && item->powerup==3) sound=pickup_snd[2];
            else return -1;
            /* Vitality/camo arrives in unit state. The existing renderer has
             * no native powerup screen-tint effect; do not invent one here. */
        } else if (v->kind!=OPENCE_PICKUP_EQUIPMENT) return -1;
    }
    hud_game_item(message,quantity,(int)(timer_ms_gettime64()*30/1000));
    if (sound!=WPN_NONE) sfx_play(sound,255,128);
    return 1;
}
static int mp_native_damage_definition(const mp_run_t *r,int32_t id) {
    if (!r->native->reports.active) return -1;
    for (unsigned i=0;i<r->native->reports.damages;i++)
        if (r->native->reports.damage[i]==(uint32_t)id && wpn_damage_at(i)) return (int)i;
    return -1;
}
static int mp_native_damage_body(const opence_authority_object_t *o) {
    if (!o || o->kind!=OPENCE_AUTH_BIPED) return GP_TARGET_NONE;
    if (o->local_unit==GP_MAX_ACTORS) return -1;
    if (o->local_unit>=GP_MAX_ACTORS || !gameplay.actors[o->local_unit].occupied) return GP_TARGET_NONE;
    return o->local_unit;
}
static int mp_native_damage_indices(const opence_damage_event_t *v,int body) {
    if (!models || player_body<0 || (unsigned)player_body>=model_count || !models[player_body].data) return -1;
    const wpn_body_t *resistance=wpn_player_body();
    if (body>=0) {
        const gameplay_actor_t *a=&gameplay.actors[body];
        const wpn_ai_fire_t *ai=a->vlink==GP_VLINK_LINKED?wpn_ai_fire_at(a->variant):NULL;
        if (!ai || ai->body==WPN_NO_BODY) return -1;
        resistance=wpn_body_at(ai->body);
    }
    if (!resistance) return -1;
    body_mesh_t mesh; int found=0;
    /* BG exports the shared cyborg collision mesh once (cyborg_mp row),
     * while player_body names the campaign cyborg row. Match actual collision
     * AND render model identities, never assume both table ordinals agree. */
    for (unsigned i=0;i<body_meshes.body_count;i++) if (body_mesh_body(&body_meshes,i,&mesh) &&
        mesh.coll_tag==resistance->coll_tag && mesh.model_tag==models[player_body].tag) { found=1; break; }
    if (!found) return -1;
    /* Native object_has_node uses render nodes; region/material use collision
     * resistance counts, never the render region count or global material. */
    if (v->node<-1 || v->region<-1 || v->material<-1 ||
        (v->node>=0 && v->node>=models[player_body].nodes) ||
        (v->region>=0 && (v->region>=8 || v->region>=mesh.region_count)) ||
        (v->material>=0 && v->material>=resistance->material_count)) return 0;
    return 1;
}
static int mp_native_static_inapplicable(const mp_run_t *r) {
    /* Audited stock map (tools/net/opence_map_audit.py, exact source identity; another map
     * fails closed). Twelve have no scenery or device native static_target can select
     * (network_damage.c:606). Rat Race's c_field_generator has a 100 shield: the host owns it;
     * the Dreamcast keeps no state for it, so the shield stays drawn. DEPARTURE, tracked. */
    return opence_content_source_map(r->native->world.ticket.source_sha256)!=NULL;
}
static int mp_native_damage(void *ctx,const opence_damage_event_t *v,const opence_authority_object_t *target) {
    mp_run_t *r=ctx;
    const int definition=mp_native_damage_definition(r,v->damage.definition_id);
    if (definition<0) return -1;
    if (v->kind==OPENCE_DAMAGE_STATIC) return mp_native_static_inapplicable(r)?0:-1;
    const int body=v->kind==OPENCE_DAMAGE_PLAYER_EFFECT?-1:mp_native_damage_body(target);
    if (body==GP_TARGET_NONE) return 0;
    if (v->kind==OPENCE_DAMAGE_KILL) {
        const int valid=mp_native_damage_indices(v,body); if (valid!=1) return valid;
    }
    if (v->body_part<-1 || v->body_part>GP_PART_HEAD) return -1;
    gameplay_native_replay_t replay; memset(&replay,0,sizeof replay);
    replay.definition=wpn_damage_at((unsigned)definition); replay.owner=GP_TARGET_NONE; replay.target=body;
    opence_authority_object_t owner;
    if (v->damage.owner_object_id!=-1 && mp_native_resolve(r,v->damage.owner_object_id,&owner)==1)
        replay.owner=mp_native_damage_body(&owner);
    replay.kind=v->kind==OPENCE_DAMAGE_PLAYER_EFFECT?GP_NATIVE_REPLAY_EFFECT:
        v->kind==OPENCE_DAMAGE_KILL?GP_NATIVE_REPLAY_KILL:GP_NATIVE_REPLAY_AFTERMATH;
    replay.scale=v->damage.scale; replay.total=v->total_damage;
    replay.shield_damage=v->shield_damage; replay.body_damage=v->body_damage;
    replay.damage_flags=v->damage.flags; replay.aftermath_flags=v->being_damaged_flags;
    memcpy(replay.origin,v->damage.origin,12); memcpy(replay.epicenter,v->damage.epicenter,12);
    memcpy(replay.hit.dir,v->damage.direction,12); memcpy(replay.hit.point,v->damage.origin,12);
    replay.hit.source=(int16_t)replay.owner;
    replay.hit.part=v->body_part<0?GP_PART_UNKNOWN:(uint8_t)v->body_part;
    replay.hit.kind=(v->damage.flags&1u)?GP_HIT_EXPLOSION:
        (v->damage.flags&8u)?GP_HIT_BULLET:GP_HIT_SCRIPTED;
    if (replay.definition->instantaneous_acceleration>=2.0f) replay.hit.flags|=GP_HITF_INSTANT;
    const int applied=gameplay_native_replay(&gameplay,&replay,&combat_world);
    if (applied<=0) return applied;
    if (v->kind==OPENCE_DAMAGE_AFTERMATH && body>=0) {
        const int slot=mp_native_slot(r,target->player);
        if (slot>=0 && r->native->life_id[slot]==target->id && r->native->life[slot]==target->generation) {
            bipmove_player_info_t pi; bipmove_kind_t kind;
            if (!amove_player_tags(&pi,&kind)) return -1;
            const float hit[3]={replay.definition->stun*replay.scale,
                replay.definition->maximum_stun*replay.scale,replay.definition->stun_time};
            if (hit[0]>0.0f) mp_motion_stun(&r->native->motion[slot],hit,pi.minimum_stun_time,
                                         pi.maximum_stun_time,gameplay.tick);
        }
    }
    if (body==-1 && v->kind!=OPENCE_DAMAGE_PLAYER_EFFECT) { zoom_level=-1; r->native->desired_zoom=-1; }
    if (v->kind==OPENCE_DAMAGE_KILL && target) {
        const int slot=mp_native_slot(r,target->player);
        if (slot>=0 && r->native->life_id[slot]==target->id && r->native->life[slot]==target->generation) {
            const int dead=mp_native_game_slot(r,(unsigned)slot);
            const int killer_slot=mp_native_slot(r,v->player);
            const int killer=killer_slot<0?MP_NONE:mp_native_game_slot(r,(unsigned)killer_slot);
            const int friendly=(v->kill_flags&1u)!=0;
            mp_kill_msgs_t messages={.to_dead=killer<0?MP_MSG_KILLED_BY_UNKNOWN:
                killer==dead?MP_MSG_KILLED_BY_SELF:friendly?MP_MSG_KILLED_BY_FRIENDLY:MP_MSG_KILLED_BY_PLAYER,
                .to_killer=killer<0 || killer==dead?MP_MSG_NONE:friendly?MP_MSG_KILLED_FRIENDLY:MP_MSG_KILLED_ENEMY};
            r->match.game.p[dead].alive=0;
            /* Native killer_score belongs to THIS kill's text. Never run
             * local score/streak/respawn rules or replace newer host rules. */
            int32_t *score=NULL,previous=0;
            if (killer>=0) {
                const int team=r->match.game.p[killer].team;
                score=r->match.game.v.teams && team>=0 && team<MP_MAX_PLAYERS?
                    &r->match.game.team_score[team]:&r->match.game.p[killer].score;
                previous=*score; *score=v->killer_score;
            }
            mp_level_kill_feed(r,&messages,dead,killer);
            if (score) *score=previous;
        }
    }
    return 1;
}
static int mp_native_fallback_kill(void *ctx,unsigned slot,const opence_authority_object_t *o) {
    mp_run_t *r=ctx; const int body=mp_native_damage_body(o);
    if (slot>=r->native->world.players.count) return 0;   /* #494: departed: dropped */
    if (body==GP_TARGET_NONE) return -1;
    const int result=gameplay_native_kill_fallback(&gameplay,body,&combat_world);
    if (result>=0 && r->native->life_id[slot]==o->id && r->native->life[slot]==o->generation)
        r->match.game.p[mp_native_game_slot(r,slot)].alive=0;
    return result;
}
static int mp_native_notice(void *ctx,const opence_host_notice_t *v) {
    (void)ctx; hud_game_print(v->text); return 1;
}
static const opence_authority_ops_t mp_native_authority_ops={
    .resolve=mp_native_resolve,.inventory_read=mp_native_inventory_read,
    .weapon_limits=mp_native_weapon_limits,.inventory_apply=mp_native_inventory_apply,
    .statistics=mp_native_statistics,.rules=mp_native_rules,.pickup=mp_native_pickup,
    .damage=mp_native_damage,.fallback_kill=mp_native_fallback_kill,.notice=mp_native_notice
};
