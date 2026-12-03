/* SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef MP_CRUMB   /* #494: level.c names the steps (test images); a harness that includes this file alone: nothing */
#define MP_CRUMB(step) ((void)0)
#endif
/* One actual distributed client tick. OpenCE899219cc game_time.c:393-524,
 * player_queues_new.c:709-715, units.c:11848-11916, weapons.c:3016.
 * The owner completes the clock ONLY after these real phases succeed. */
static net_action_t mp_native_action(const opence_player_input_t *input) {
    net_action_t action={0};
    action.yaw=input->yaw;action.pitch=input->pitch;
    action.throttle_i=input->throttle[0];action.throttle_j=input->throttle[1];
    action.weapon=(int8_t)input->weapon;action.grenade=(int8_t)input->grenade;action.zoom=(int8_t)input->zoom;
    const uint32_t n=input->controls;
    if (n&1u) action.flags|=NET_INPUT_CROUCH;
    if (n&2u) action.flags|=NET_INPUT_JUMP;
    if (n&64u) action.flags|=NET_INPUT_ACTION|NET_INPUT_RELOAD; /* stock BG has no manual device/powerup action */
    if (n&128u) action.flags|=NET_INPUT_MELEE;
    if (n&1024u) action.flags|=NET_INPUT_RELOAD;
    if (n&2048u) action.flags|=NET_INPUT_FIRE;
    if (n&4096u) action.flags|=NET_INPUT_SECONDARY;
    if (n&8192u) action.flags|=NET_INPUT_GRENADE;
    if (n&16384u) action.flags|=NET_INPUT_SWAP;
    return action;
}
static int mp_native_move(mp_run_t *r,unsigned slot,const net_action_t *action,
        const bipmove_player_info_t *pi,const bipmove_kind_t *kind) {
    const opence_player_inbox_t *unit=&r->native->world.players.player[slot];
    const int own=slot==r->native->world.players.local_slot;
    if (!(unit->valid&OPENCE_PLAYER_BOUND) || !(unit->unit.flags&OPENCE_UNIT_ALIVE)) return 1;
    gameplay_actor_t *actor=own?NULL:&gameplay.actors[unit->local_unit];
    if (own?gameplay.player.dead:!actor->occupied || actor->state==GP_DEAD) return 1;
#if defined(DCE_XP_VEHICLES) && DCE_XP_VEHICLES
    /* XP_VEHICLES: a seated unit does not walk; the seat places it (mp_native_vehicles_frame), the host drives from the same input (throttle, yaw) */
    if (own?player_vehicle>=0:(actor->ai_flags&GP_AI_SEATED)!=0) return 1;
    if (own && opence_vehicle_exit_hold(&r->native->veh_exit,(uint32_t)gameplay.tick)) return 1;   /* out of a seat: still until the host's position */
#endif
    mp_motion_t *motion=&r->native->motion[slot];
    float *position=own?gameplay.player_pos:actor->pos;
    float before[3];memcpy(before,position,12);
    float *knock=own?gameplay.player.knock:gameplay.knock_actor[unit->local_unit];
    const float units=own?1.0f:30.0f;
    if (knock[0]!=0 || knock[1]!=0 || knock[2]!=0) {
        motion->velocity[0]+=knock[0]*units;motion->velocity[1]+=knock[1]*units;
        motion->fall-=knock[2]*units;motion->grounded=0;motion->grounded_ticks=0;
        memset(knock,0,12);
    }
    mp_motion_stun_tick(motion,gameplay.tick);
    const float stun=own?gameplay.player.body_stun:motion->stun;
    const opence_authority_player_t *authority=&r->native->authority.player[slot];
    const float speed=authority->rules_valid?authority->rules.speed*(1.0f/16384):1.0f;
    float impact=0;
    const int events=own?mp_motion_local_step(motion,action,pi,kind,speed,stun,position,player_clip,NULL,&impact):
        mp_motion_step(motion,unit->local_unit,actor->id,action,pi,kind,speed,stun,position,player_clip,NULL,&impact);
    if (events<0) return 0;
    /* The server computes fall harm. Client contact still advances its true
     * grounded/air history, landing animation and movement recovery. */
    (void)mp_motion_landing_damage(motion,events,impact);
    float *velocity=own?gameplay.player_vel:actor->vel;
    for (unsigned k=0;k<3;k++) velocity[k]=position[k]-before[k];
    const int proxy=own?r->native->pose_actor:unit->local_unit;
    if (proxy<0 || proxy>=GP_MAX_ACTORS) return 0;
    gameplay_actor_t *body=&gameplay.actors[proxy];
    if (own) {
        memcpy(body->pos,position,12);memcpy(body->vel,velocity,12);
        body->health=body->max_body*gameplay.player.health*0.01f;body->shield=body->max_shield*gameplay.player.shield*0.01f;
        yaw=action->yaw;pitch=action->pitch;
        player_head=COLL_HEAD-motion->crouch*(COLL_HEAD-COLL_CROUCH_HEAD);
        player_fall=motion->fall;player_grounded=motion->grounded;
        walk_vel[0]=motion->velocity[0];walk_vel[1]=motion->velocity[1];
        gameplay.player.crouched=motion->crouch>0.5f;
        memcpy(cam,position,12);cam[2]+=kind->standing_camera_height+motion->crouch*(kind->crouching_camera_height-kind->standing_camera_height);
        set_camera();
    } else r->pitch[mp_native_game_slot(r,slot)-1]=action->pitch;
    body->yaw=action->yaw;body->target=GP_TARGET_NONE;
    body->move_dir=mp_body_move_dir(velocity[0],velocity[1],action->yaw);
    body->moving=shz_vec2_magnitude_sqr(shz_vec2_init(velocity[0],velocity[1]))>1.0e-8f;
    body->state=body->moving?GP_MOVE:GP_IDLE;
    return 1;
}
static void mp_native_throw(mp_run_t *r,unsigned slot,int body,const float eye[3],const float direction[3],float power) {
    uint8_t *grenades=r->native->grenades[slot],*type=&r->native->grenade_type[slot];
    if (body==-1) {
        gameplay.player.grenades=grenades[0];gameplay.player.plasma_grenades=grenades[1];gameplay.player.grenade_type=*type;
        (void)gameplay_throw_grenade_power(&gameplay,eye,direction,power);
        grenades[0]=gameplay.player.grenades;grenades[1]=gameplay.player.plasma_grenades;*type=gameplay.player.grenade_type;
    } else (void)gameplay_mp_human_throw(&gameplay,body,eye,direction,power,&grenades[0],&grenades[1],type);
}
static int mp_native_arms(mp_run_t *r,unsigned slot,const net_action_t *action,
        const bipmove_player_info_t *pi,const bipmove_kind_t *kind) {
    const opence_player_inbox_t *unit=&r->native->world.players.player[slot];
    const int own=slot==r->native->world.players.local_slot;
    gthrow_t *throwing=own?&player_throw:&r->gthrow[mp_native_game_slot(r,slot)-1];
    if (!(unit->valid&OPENCE_PLAYER_BOUND) || !(unit->unit.flags&OPENCE_UNIT_ALIVE) ||
        (own?gameplay.player.dead:gameplay.actors[unit->local_unit].state==GP_DEAD)) {
        memset(throwing,0,sizeof *throwing);return 1;
    }
    const int body=own?-1:unit->local_unit;
    const float *position=own?gameplay.player_pos:gameplay.actors[body].pos;
    mp_motion_t *motion=&r->native->motion[slot];
    const float eye[3]={position[0],position[1],position[2]+kind->standing_camera_height+
        motion->crouch*(kind->crouching_camera_height-kind->standing_camera_height)};
    const shz_sincos_t y=shz_sincosf(action->yaw),p=shz_sincosf(action->pitch);
    const float direction[3]={p.cos*y.cos,p.cos*y.sin,p.sin};
    weapon_t *w=mp_native_weapon(r,slot);opence_weapons_t *inventory=&r->native->inventory[slot];
    if (opence_weapons_request(inventory,action->weapon)!=1) return 0;
    const int selected=opence_weapons_ready(inventory,w,gthrow_busy(throwing)||weapon_melee_busy(w),(int32_t)gameplay.tick);
    if (selected<0) return 0;
    if (own && selected) {viewmodel_init();zoom_level=-1;}
    if (inventory->current<0) return 1;
    const wpn_def_t *definition=weapon_def(w->kind);
    const int zoom=!selected && !gthrow_busy(throwing) && !weapon_melee_busy(w) && w->reload_t<=0 &&
        action->zoom>=0 && action->zoom<definition->zoom_levels?action->zoom:-1;
    if (own) zoom_level=zoom;
    uint8_t *grenades=r->native->grenades[slot],*grenade_type=&r->native->grenade_type[slot];
    if (!gthrow_busy(throwing) && action->grenade>=0 && action->grenade<2 && grenades[(unsigned)action->grenade])
        *grenade_type=(uint8_t)action->grenade;
    const int swinging=weapon_melee_busy(w);
    int melee_started=0;
    if (!swinging && (action->flags&NET_INPUT_MELEE) && weapon_melee_begin(w,zoom>=0)) {
        melee_started=1;
        if (gthrow_busy(throwing)) {
            const float power=gthrow_interrupt(throwing,gameplay.tick);
            if (power>=0) mp_native_throw(r,slot,body,eye,direction,power);
        }
        if (own && fp_ready) fp_message(&fp,FP_MSG_MELEE);
    }
    if ((action->flags&NET_INPUT_GRENADE) && (grenades[0]||grenades[1]) && !weapon_melee_busy(w) &&
        w->reload_t<=0 && !(definition->flags&WPN_FLAG_PREVENTS_GRENADES) && mp_level_throw_begin(throwing,w->kind)) {
        if (!grenades[*grenade_type]) *grenade_type^=1;
        const wpn_grenade_def_t *grenade=weapon_grenade(*grenade_type);
        if (grenade && grenade->throw_sound!=WPN_NONE) world_sound(eye,grenade->throw_sound,200);
        if (own) {zoom_level=-1;if (fp_ready) fp_message(&fp,FP_MSG_THROW_GRENADE);}
    }
    if (gthrow_step_online(throwing,gameplay.tick,action->flags&NET_INPUT_GRENADE)==GTHROW_EV_RELEASE)
        mp_native_throw(r,slot,body,eye,direction,1);
    const int busy=gthrow_busy(throwing)||weapon_melee_busy(w);
    const int before=w->mag;
    const int events=weapon_update(w,GP_STEP,!busy&&(action->flags&NET_INPUT_FIRE),
        !busy&&(action->flags&NET_INPUT_RELOAD),eye,direction);
    const int melee=swinging&&!melee_started?weapon_melee_update(w,GP_STEP):0;
    if (melee&WPN_MELEE_SOUND) world_sound(eye,weapon_melee(w->kind)->anim_sound,200);
    if (melee&WPN_MELEE_HIT) {
        {
            const float forward=shz_vec2_dot(shz_vec2_init(motion->velocity[0],motion->velocity[1]),shz_vec2_init(y.cos,y.sin));
            float scale=pi->run_forward_speed>0?shz_clampf(shz_divf(forward,pi->run_forward_speed),0,1):1;
            if (motion->air_ticks>15) scale=1.5f;
            const gameplay_melee_t hit=own?gameplay_melee(&gameplay,eye,direction,weapon_melee(w->kind),scale,&combat_world):
                gameplay_mp_human_melee(&gameplay,body,eye,direction,weapon_melee(w->kind),scale,yaw,&combat_world);
            if (hit.hit && hit.material!=0xffffu) {
                world_sound(eye,weapon_melee_hit_sound(hit.material),200);
                world_sound(eye,weapon_melee(w->kind)->damage_sound,200);
            }
        }
    }
    if (events&(WPN_EV_FIRE|WPN_EV_FIRE2)) {
        world_sound(eye,weapon_fire_sound(w),220);
        if (own) {
            float muzzle[3];player_hand_muzzle(muzzle);fx_muzzle(&fx_pool,muzzle,!weapon_hitscan(w));
            fire_player_shot(direction,eye,muzzle);rumble_fire_weapon(w->kind,(events&WPN_EV_FIRE2)!=0);
        } else (void)mp_fire_human_weapon(w,zoom>=0,eye,direction,body);
    }
    if (events&WPN_EV_RELOAD) {world_sound(eye,weapon_reload_sound(w),200);if (own) zoom_level=-1;}
    if (events&WPN_EV_DRY) world_sound(eye,weapon_empty_sound(w),200);
    opence_weapons_note(inventory,w,(int32_t)gameplay.tick,events);
    const int proxy=own?r->native->pose_actor:body;
    if (proxy>=0 && proxy<GP_MAX_ACTORS) gameplay.actors[proxy].weapon=(uint8_t)w->kind;
    if (own) {
        gameplay.player.grenades=grenades[0];gameplay.player.plasma_grenades=grenades[1];gameplay.player.grenade_type=*grenade_type;
        viewmodel_update(GP_STEP,events,before,0);
    }
    return 1;
}
static int mp_native_note_position(mp_run_t *r) {
    const unsigned slot=r->native->world.players.local_slot;
    const opence_player_inbox_t *inbox=&r->native->world.players.player[slot];
    const int alive=(inbox->valid&OPENCE_PLAYER_BOUND) && (inbox->unit.flags&OPENCE_UNIT_ALIVE) && !gameplay.player.dead;
#if defined(DCE_XP_VEHICLES) && DCE_XP_VEHICLES
    /* XP_VEHICLES: a rider's position is its seat's; native clients send none (network_distributed.c:2167-2172), and opence_prediction refuses a
     * riding state. Noted as no unit, as a death is: the next on-foot state starts a fresh prediction. */
    if (alive && (player_vehicle>=0 || (inbox->unit.parts&OPENCE_UNIT_RIDING)))
        return opence_prediction_note(&r->native->prediction,(int32_t)gameplay.tick,-1,0,NULL,-1)==1;
#endif
    if (opence_prediction_note(&r->native->prediction,(int32_t)gameplay.tick,alive?inbox->native_id:-1,
        alive?inbox->local_generation:0,alive?gameplay.player_pos:NULL,-1)!=1) return 0;
    if (!alive) return 1;
    opence_unit_state_t state=inbox->unit;
    state.flags&=(uint8_t)~OPENCE_UNIT_PREDICTED;
    memcpy(state.position,gameplay.player_pos,12);
    /* Actual upright biped object's yaw transform, not the independently
     * pitched aim direction sent by the player-control stream. */
    const shz_sincos_t y=shz_sincosf(yaw);
    const float forward[3]={y.cos,y.sin,0},up[3]={0,0,1};
    if (!opence_prediction_pack(state.velocity,gameplay.player_vel,1024) ||
        !opence_prediction_pack(state.forward,forward,32767) || !opence_prediction_pack(state.up,up,32767)) return 0;
    uint8_t bytes[128];
    const size_t n=opence_prediction_take(&r->native->prediction,&state,inbox->local_generation,bytes,sizeof bytes);
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
    /* Upload on a modem: where it is every 4th tick, with its input. */
    if (n && r->native->lobby->transport.slow_line && gameplay.tick%4u) return 1;
#endif
    return n && opence_transport_datagram(&r->native->lobby->transport,bytes,n)>=0;
}
/* F-XP-POSTGAME: the host ended the match (rules postgame_state or game over, mp_native_postgame_poll).
 * No client tick, no input, no datagram from here: the report on the scores the host last gave, its count
 * from wall time (mp_native_postgame_ticks), then A / B (mp_end_frame: edges only, the prompt up). */
static int mp_native_postgame_frame(mp_run_t *r,float dt) {
    mp_native_postgame_begin(r);
    r->match.game.over=1;   /* latched: a later rules frame never reopens play */
    r->end_ticks=mp_native_postgame_ticks(r->last_tick,(uint32_t)timer_ms_gettime64());
    controls_input_t input;controls_dc_poll(&input,dt);
    controller_missing=!(input.have_pad||input.have_keyboard);
    if (mp_pause_open) (void)mp_pause_frame();   /* the match ended under it: it closes */
    if (mp_end_frame()) {mp_leave=1;return 0;}
    set_camera();sync_actor_models();
    dialogue_poll();render();
    return !loading_error&&!mp_leave;
}
#if SERIAL_VERBOSE
static void mp_native_ceiling_row(const mp_native_t *n) {
    unsigned bound=0;
    for (unsigned i=0;i<n->world.players.count;i++) bound+=(n->world.players.player[i].valid&OPENCE_PLAYER_BOUND)!=0;
    ceiling_row("XPCEIL",n->world.players.count,bound,n->world.objects,n->lobby?n->lobby->transport.received_bytes:0u);
}
#endif
static int mp_native_frame(const controls_t *ctl,float dt) {
    mp_run_t *r=mp_run;mp_native_t *n=r->native;
    MP_CRUMB("native frame begin");   /* #494: the WD row names the last step of a frame that never ended */
    if (r->match.game.over || r->last_tick) return mp_native_postgame_frame(r,dt);
    mp_native_take_joined(r);   /* players the host added since the last frame (packet 21) */
    if (n->tick.reset_pending) {
        if (!opence_tick_ack_reset(&n->tick,n->tick.epoch)) goto failed;
        gameplay.tick=n->tick.tick;
        if (opence_control_rebase(&n->control,(int32_t)gameplay.tick)<0 ||
            opence_authority_rebase(&n->authority,(int32_t)gameplay.tick)!=1) goto failed;
    }
    controls_input_t input;controls_dc_poll(&input,dt);
    controller_missing=!(input.have_pad||input.have_keyboard);
    const int was_open=mp_pause_open;
    if (input.start && !n->start) mp_pause_toggle();
    n->start=(uint8_t)input.start;
    if (mp_pause_open && mp_pause_frame()==1) return 0;
    controls_out_t controls;
    const controls_map_t *map=controls_effective_map(ctl->maps,ctl->scheme,&input);
    hud_controls=map;
    controls_eval(map,ctl->scheme==SCHEME_KEY_MOUSE?controls_key_mouse_pad_map():controls_keyboard_mouse_extra_map(),
        &input,&n->controls,dt,&controls);
#if defined(DCE_XP_QA_AUTOPILOT) && DCE_XP_QA_AUTOPILOT
    if (!mp_pause_open) mp_native_autopilot(r,&controls);   /* test images only: the QA script plays the local player */
#endif
    /* A dead body is the host's object until the host deletes it: never "death done", which would
     * let populate_actors or a new spawn take its slot from under the world binding. */
    for (unsigned qd=0;qd<GP_MAX_ACTORS;qd++) {
        gameplay_actor_t *d=&gameplay.actors[qd];
        if (d->occupied && d->state==GP_DEAD && d->death_age>d->death_duration) d->death_age=d->death_duration;
    }
    const int blocked=controller_missing||was_open||mp_pause_open||player_input_off;
    if (!blocked) {
        const float sensitivity=(float)ctl->look_sens/5.0f,sign=ctl->invert_y?-1.0f:1.0f;
        const aim_control_t *aim=aim_tags_control();
        const aim_weapon_t *gun=aim_tags_weapon(weapon.kind);
        const float zoom=zoom_level>=0&&gun?1.0f/aim_zoom_magnification(gun,zoom_level):1.0f;
        const float right=controls.value[ACT_LOOK_RIGHT]-controls.value[ACT_LOOK_LEFT];
        const float up=(controls.value[ACT_LOOK_UP]-controls.value[ACT_LOOK_DOWN])*sign;
        yaw+=aim_look_rate(aim,0,-right,&aim_yaw_accel,dt)*sensitivity*zoom*dt*30-
            controls.mouse_look[0]*MOUSE_RADIANS_PER_PIXEL*sensitivity*zoom;
        pitch+=aim_look_rate(aim,1,up,NULL,dt)*sensitivity*zoom*dt*30-
            controls.mouse_look[1]*MOUSE_RADIANS_PER_PIXEL*sensitivity*zoom*sign;
        pitch=shz_clampf(pitch,-1.4922565f,1.4922565f);
        const unsigned local=n->world.players.local_slot;
        if (controls.pressed&(1u<<ACT_CROUCH)) n->crouch^=1;
        if (controls.pressed&(1u<<ACT_SWITCH_WEAPON)) {
            for (int k=1;k<=4;k++) {const int choice=(n->inventory[local].current+k+4)%4;
                if (n->inventory[local].slot[choice].generation) {n->desired_weapon=(int8_t)choice;break;}}
        }
        if (controls.pressed&(1u<<ACT_SWITCH_GRENADE)) {
            const unsigned other=n->grenade_type[local]^1u;
            if (n->grenades[local][other]) n->desired_grenade=(int8_t)other;
        }
        if (controls.pressed&(1u<<ACT_ZOOM)) {
            n->desired_zoom++;
            if (n->desired_zoom>=weapon_def(weapon.kind)->zoom_levels) n->desired_zoom=-1;
        }
    }
    /* input_xbox.c391-423 observes wall-clock button duration, including
     * zero-game-tick frames. Inhibition makes the effective hold count zero. */
    const int action_held=(controls.held&(1u<<ACT_RELOAD))!=0;
    const uint32_t now=(uint32_t)timer_ms_gettime64();
    if (!action_held) {n->action_down=0;n->action_hold=0;}
    else if (!n->action_down) {n->action_down=1;n->action_down_ms=now;n->action_hold=1;}
    else {const uint32_t held=1u+(uint32_t)(((uint64_t)(now-n->action_down_ms)*30u)/1000u);
        n->action_hold=(uint16_t)(held>255?255:held<2?2:held);}
    opence_control_sample_t sample={.generation=n->world.ticket.generation,
        .observed_host_tick=n->world.host_clock?(int32_t)n->world.host_tick:-1,.yaw=yaw,.pitch=pitch,
        .weapon=n->desired_weapon,.grenade=n->desired_grenade,.zoom=n->desired_zoom,
        .crouch=n->crouch,.pickup_swap=(uint8_t)(n->action_hold>=n->minimum_swap_ticks),.blocked=(uint8_t)blocked,.clock_held=(uint8_t)opence_clock_held(&n->tick.clock)};
    if (opence_control_sample(&n->control,&n->world.players,&controls,&sample)!=1 || opence_tick_frame(&n->tick,dt)<0) goto failed;
    bipmove_player_info_t pi;bipmove_kind_t kind;
    if (!amove_player_tags(&pi,&kind)) goto failed;
    gameplay_set_stun_limits(pi.minimum_stun_time,pi.maximum_stun_time);
    MP_CRUMB("native ticks");
    while (n->tick.due) {
        opence_tick_token_t token;opence_player_input_t local;
        if (opence_tick_begin(&n->tick,&token)!=1 || opence_control_action(&n->control,&local)!=1 || gameplay.tick!=token.tick) goto failed;
        net_action_t action[OPENCE_XP_PLAYERS];
        const unsigned players=n->world.players.count;
        action[n->world.players.local_slot]=mp_native_action(&local);
        for (unsigned remote=0;remote<players;remote++) {
            if (remote==n->world.players.local_slot) continue;
            opence_relayed_action_t relay;uint16_t buttons;
            memset(&action[remote],0,sizeof action[remote]);
            action[remote].weapon=n->inventory[remote].desired;action[remote].grenade=n->grenade_type[remote];action[remote].zoom=-1;
            const opence_player_inbox_t *other=&n->world.players.player[remote];
            if ((other->valid&OPENCE_PLAYER_BOUND) && other->local_unit<GP_MAX_ACTORS) {
                action[remote].yaw=gameplay.actors[other->local_unit].yaw;action[remote].pitch=r->pitch[mp_native_game_slot(r,remote)-1];
            }
            if (opence_authority_action(&n->authority,remote,&relay,&buttons)>0) {
                opence_player_input_t input_action={.yaw=(uint16_t)relay.yaw*(6.28318530718f/65536),
                    .pitch=relay.pitch*(6.28318530718f/65536),.weapon=relay.weapon,.grenade=relay.grenade,.zoom=relay.zoom,
                    .controls=buttons,.trigger=relay.trigger*(1.0f/255),
                    .throttle={relay.throttle[0]*(1.0f/127),relay.throttle[1]*(1.0f/127)}};
                action[remote]=mp_native_action(&input_action);
            }
        }
        for (unsigned slot=0;slot<players;slot++)
            if (!mp_native_move(r,slot,&action[slot],&pi,&kind) || !mp_native_arms(r,slot,&action[slot],&pi,&kind)) goto failed;
        if (!gameplay_update_native_tick(&gameplay,token.tick,&combat_world)) goto failed;
        att_update(GP_STEP);fx_update(&fx_pool,GP_STEP);update_tracers(GP_STEP);rumble_tick(GP_STEP);
        if (opence_tick_complete(&n->tick,&token)!=1 || opence_control_complete(&n->control,(int32_t)token.tick)!=1) goto failed;
        gameplay.tick=n->tick.tick;r->match.game.tick=(int32_t)gameplay.tick;
        sync_actor_models();
        if (opence_authority_tick(&n->authority,&n->world.players,(int32_t)gameplay.tick,n->prediction.round_trip)<0 ||
            !mp_native_note_position(r) || !mp_native_send(r)) goto failed;
    }
#if defined(DCE_XP_VEHICLES) && DCE_XP_VEHICLES
    {   /* the host's vehicles, eased; a seated player is placed at the seat (vehicle_player_frame writes the feet and the camera) */
        float feet[3];memcpy(feet,gameplay.player_pos,12);
        mp_native_vehicles_frame(dt,feet);
        if (player_vehicle>=0) memcpy(gameplay.player_pos,feet,12);
    }
#endif
#if SERIAL_VERBOSE
    mp_native_ceiling_row(n);
#endif
    MP_CRUMB("native render");
    set_camera();sync_actor_models();dead_camera_frame(dt);
    dialogue_poll();render();
    MP_CRUMB("native frame end");
    return !loading_error && !mp_leave;
failed:
    snprintf(campaign_error,sizeof campaign_error,"Native client simulation failed");
    opence_tick_close(&n->tick);return 0;
}
