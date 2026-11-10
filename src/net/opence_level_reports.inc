/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Included by level.c after the actual native object adapters.
 * OpenCE899219cc network_damage.c:748-805,2872-2901;
 * units.c:9232-9263. No network callback can grant trusted damage replay. */
static const opence_world_object_t *mp_native_body(mp_run_t *r,int actor) {
    const unsigned local=actor==-1?GP_MAX_ACTORS:(unsigned)actor;
    for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++) {
        const opence_world_object_t *o=&r->native->world.object[i];
        /* a retired or placeholder binding (dropped) names no body */
        if (o->active && !o->dropped && o->kind==OPENCE_WORLD_BIPED && o->local_unit==local) return o;
    }
    return NULL;
}
static int mp_native_centre(mp_run_t *r,int actor,float centre[3]) {
    const int slot=actor==-1?r->native->pose_actor:actor;
    if (slot<0 || slot>=GP_MAX_ACTORS || !gameplay.actors[slot].occupied || player_body<0 ||
        (unsigned)player_body>=model_count) return 0;
    const gameplay_actor_t *a=&gameplay.actors[slot];
    const model_t *m=&models[player_body];
    if (!m->graph || !m->rig || !m->nodes || m->nodes>ANIM_MAX_NODES) return 0;
    anim_mat_t skin[ANIM_MAX_NODES],bind,node;
    pose_actor(m,&a->anim,actor_fire[slot].id==a->id?&actor_fire[slot]:NULL,a,skin);
    model_node_bind(m,0,&bind);anim_mat_mul(&skin[0],&bind,&node);
    const shz_vec3_t off=shz_vec3_init(r->native->bounding_offset[0],r->native->bounding_offset[1],r->native->bounding_offset[2]);
    shz_vec3_t point=shz_vec3_init(node.elem[9],node.elem[10],node.elem[11]);
    point=shz_vec3_add(point,shz_vec3_scale(shz_vec3_init(node.elem[0],node.elem[1],node.elem[2]),off.x));
    point=shz_vec3_add(point,shz_vec3_scale(shz_vec3_init(node.elem[3],node.elem[4],node.elem[5]),off.y));
    point=shz_vec3_add(point,shz_vec3_scale(shz_vec3_init(node.elem[6],node.elem[7],node.elem[8]),off.z));
    float rotation_matrix[9];rotation(actor==-1?yaw:a->yaw,0,0,rotation_matrix);
    const float *position=actor==-1?gameplay.player_pos:a->pos;
    for (unsigned k=0;k<3;k++) centre[k]=position[k]+shz_vec3_dot(point,
        shz_vec3_init(rotation_matrix[k*3],rotation_matrix[k*3+1],rotation_matrix[k*3+2]));
    return 1;
}
int gameplay_native_client(const gameplay_t *g) {
    return g==&gameplay && mp_mode==3 && mp_run;
}
void gameplay_native_projectile_created(const gameplay_t *g,const gameplay_projectile_t *p) {
    if (!gameplay_native_client(g) || !p || p<g->projectiles || p>=g->projectiles+GP_MAX_PROJECTILES) return;
    mp_native_projectile_t *receipt=&mp_run->native->projectile[p-g->projectiles];
    memset(receipt,0,sizeof *receipt);receipt->serial=p->serial;receipt->unit=-1;receipt->player=255;
    const opence_world_object_t *owner=mp_native_body(mp_run,p->owner);
    if (owner) { receipt->unit=owner->native_id;receipt->generation=owner->generation;receipt->player=owner->owner; }
}
void gameplay_native_projectile_scope(const gameplay_t *g,const gameplay_projectile_t *p) {
    if (gameplay_native_client(g)) mp_run->native->projectile_scope=p?p->serial:0;
}
static int mp_native_report(mp_run_t *r,int owner,int target,const wpn_damage_def_t *definition,
        const float origin[3],const float epicenter[3],const float direction[3],const float *normal,
        float scale,unsigned flags,int material_type) {
    const opence_world_object_t *victim=mp_native_body(r,target);
    const opence_world_object_t *attacker=mp_native_body(r,owner);
    unsigned player=attacker?attacker->owner:255;
    int32_t owner_id=attacker?attacker->native_id:-1;
    if (r->native->projectile_scope) {
        player=255;owner_id=-1;
        for (unsigned i=0;i<GP_MAX_PROJECTILES;i++) {
            const mp_native_projectile_t *receipt=&r->native->projectile[i];
            if (receipt->serial==r->native->projectile_scope) { player=receipt->player;owner_id=receipt->unit;break; }
        }
    }
    const unsigned local=r->native->world.players.local_slot;
    if (!victim || player!=r->native->world.players.roster[local] || owner_id==-1 ||
        !definition || !origin || !epicenter || !direction) return GP_HIT_NATIVE_DROPPED;
    unsigned damage=0;
    while (damage<r->native->reports.damages && wpn_damage_at(damage)!=definition) damage++;
    if (damage==r->native->reports.damages) return GP_HIT_NATIVE_DROPPED;
    opence_hit_report_t report={0};
    report.target_id=victim->native_id;report.damage.definition_id=(int32_t)r->native->reports.damage[damage];
    report.damage.flags=flags;report.damage.owner_player=(uint8_t)player;
    report.damage.owner_team=r->native->authority.team[local];report.damage.owner_object_id=owner_id;
    memcpy(report.damage.origin,origin,12);memcpy(report.damage.epicenter,epicenter,12);
    memcpy(report.damage.direction,direction,12);report.damage.scale=scale;report.damage.multiplier=1;
    report.damage.material_type=(int16_t)material_type;
    memcpy(report.target_position,target==-1?gameplay.player_pos:gameplay.actors[target].pos,12);
    report.node=report.region=report.material=-1;
    if (normal) {memcpy(report.normal,normal,12);report.has_normal=1;}
    report.observed_host_tick=r->native->world.host_clock?(int32_t)r->native->world.host_tick:-1;
    return opence_reports_observe(&r->native->reports,r->native->world.ticket.generation,
        r->native->world.ticket.revision,(int32_t)gameplay.tick,&report,victim->generation)?
        GP_HIT_NATIVE_REPORTED:GP_HIT_NATIVE_DROPPED;
}
int gameplay_native_hitscan_hit(const gameplay_t *g,const gameplay_native_hit_t *hit,const gameplay_world_t *world) {
    (void)world;
    if (!gameplay_native_client(g)) return GP_HIT_NOT_NATIVE;
    if (!hit || hit->target_kind!=GP_NATIVE_HIT_BODY) return GP_HIT_NATIVE_DROPPED;
    return mp_native_report(mp_run,hit->owner,hit->target,wpn_projectile_damage(weapon_projectile(hit->projectile_index),0),
        hit->point,hit->point,hit->direction,hit->normal,hit->scale,8,-1);
}
int gameplay_native_damage(const gameplay_t *g,const gameplay_native_damage_t *hit,const gameplay_world_t *world) {
    (void)world;
    if (!gameplay_native_client(g)) return GP_HIT_NOT_NATIVE;
    if (!hit) return GP_HIT_NATIVE_DROPPED;
    const float *origin=hit->point,*epicenter=hit->point;
    float head[3],centre[3];
    unsigned flags=(hit->area?1u:0u)|(hit->weapon?8u:0u)|(hit->bypass?32u:0u);
    if (hit->hit && hit->hit->kind==GP_HIT_MELEE) {
        if (!mp_native_centre(mp_run,hit->owner,centre)) return GP_HIT_NATIVE_DROPPED;
        bipmove_player_info_t pi;bipmove_kind_t kind;
        if (!amove_player_tags(&pi,&kind)) return GP_HIT_NATIVE_DROPPED;
        const opence_world_object_t *attacker=mp_native_body(mp_run,hit->owner);
        const int slot=attacker?mp_native_slot(mp_run,attacker->owner):-1;
        if (slot<0) return GP_HIT_NATIVE_DROPPED;
        const float *position=hit->owner==-1?gameplay.player_pos:gameplay.actors[hit->owner].pos;
        memcpy(head,position,12);
        head[2]+=kind.standing_camera_height+mp_run->native->motion[slot].crouch*(kind.crouching_camera_height-kind.standing_camera_height);
        origin=head;epicenter=centre;flags=1;
    }
    return mp_native_report(mp_run,hit->owner,hit->target,hit->definition,origin,epicenter,
        hit->direction,NULL,hit->scale,flags,-1);
}
static int mp_native_report_current(void *ctx,int32_t id,uint32_t generation) {
    const opence_world_object_t *o=opence_world_find(&((mp_run_t *)ctx)->native->world,id);
    return o && !o->dropped && o->generation==generation;   /* a report about a retired body is not current */
}
static int mp_native_send(mp_run_t *r) {
    uint8_t bytes[OPENCE_TRANSPORT_TX_BYTES];size_t n;
    opence_transport_t *transport=&r->native->lobby->transport;
    /* Fire origin always precedes any reliable reports for this tick. Native
     * camera-origin weapons have a genuine zero camera offset. */
    if ((int64_t)gameplay.tick-r->native->fire_origin_tick>=8) {
        const opence_fire_origin_t origin={.player=r->native->world.players.roster[r->native->world.players.local_slot]};
        if (!opence_dist_encode_fire_origin(bytes+8,sizeof bytes-8,&origin)) return 0;
        n=opence_dist_frame(bytes,sizeof bytes,OPENCE_DIST_FIRE_ORIGINS,1,(int32_t)gameplay.tick,
            bytes+8,8,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT);
        if (!n || opence_transport_datagram(transport,bytes,n)<0) return 0;
        r->native->fire_origin_tick=(int32_t)gameplay.tick;
    }
    n=opence_control_take(&r->native->control,bytes,sizeof bytes);
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
    /* Upload on a modem: input every 4th tick. Each input carries 4 ticks of buttons, so no press
     * is lost; a host stands a player still only after 10 silent ticks. */
    if (n && transport->slow_line && (gameplay.tick%4u)) n=0;
#endif
    /* Network version 42: a dropped datagram delta (kinds 99/100) asks the host for keys: bit 0 of the pad
     * byte, byte 3 of the input's header, in the next input sent (the host sends keys at most once in 0.5 s),
     * then the flag clears. */
    if (n && r->native->world.need_keys) bytes[8+3]|=1u;
    if (n) {
        const int sent_input=opence_transport_datagram(transport,bytes,n);
        if (sent_input<0) return 0;
        if (sent_input>0 && (bytes[8+3]&1u)) r->native->world.need_keys=0;
    }
    opence_reports_receipt_t receipt;
    n=opence_reports_take(&r->native->reports,(int32_t)gameplay.tick,mp_native_report_current,r,bytes,sizeof bytes,&receipt);
    if (n) {
        const int sent=opence_transport_reliable(transport,bytes,n);
        if (sent<0 || (sent && !opence_reports_commit(&r->native->reports,&receipt))) return 0;
    }
    return 1;
}
