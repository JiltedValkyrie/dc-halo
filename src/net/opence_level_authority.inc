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
    /* #544: the type's player score from the host's statistics union (Chupathingy game.h multiplayer_statistics): King's time_on_hill (+0),
     * CTF's flag_scores (+4) */
    if (r->match.game.v.mode==MP_MODE_KING) p->score=(int16_t)((uint16_t)v->multiplayer[0]|(uint16_t)v->multiplayer[1]<<8);
    if (r->match.game.v.mode==MP_MODE_CTF) p->score=(int16_t)((uint16_t)v->multiplayer[4]|(uint16_t)v->multiplayer[5]<<8);
    if (r->match.game.v.mode==MP_MODE_ODDBALL) {   /* #543: oddball_statistics: time_with_the_ball +0, ball_carrier_kills +2, kills_as_ball_carrier +4 (the score is the state's) */
        mp_oddball_t *o=&r->mode_st.oddball; const unsigned gs=(unsigned)mp_native_game_slot(r,slot);
        o->time_with_ball[gs]=(uint16_t)((uint16_t)v->multiplayer[0]|(uint16_t)v->multiplayer[1]<<8);
        o->carrier_kills[gs]=(uint16_t)((uint16_t)v->multiplayer[2]|(uint16_t)v->multiplayer[3]<<8);
        o->kills_as_carrier[gs]=(uint16_t)((uint16_t)v->multiplayer[4]|(uint16_t)v->multiplayer[5]<<8);
    }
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
/* #542: the host's CTF state (game_engine_ctf_read_network_state, game_engine_ctf.c:1645-1730): the scores first, the end, then the host's
 * events since the last state shown as the host showed them (by the flag's team: the grab, the return, then the capture; the first state after
 * the load only corrects). Messages reach the local player only (multiplayer_message); the lines and sounds are mp_ctf.h's. */
static void mp_native_ctf_show(mp_run_t *r,unsigned t,const opence_ctf_state_t *v) {
    mp_game_t *g=&r->match.game;
    const opence_ctf_state_t *was=&r->native->ctf;
    if (v->grabs[t]!=was->grabs[t]) {   /* ctf_show_grab */
        const int p=mp_native_ctf_player(r,v->grabbers[t]);
        if (p>=0) {
            const int team=g->p[p].team;
            mp_level_sound(r,team?MP_CTF_SND_BLUE_HAS_FLAG:MP_CTF_SND_RED_HAS_FLAG);
            mp_level_mode_msg(r,MP_CTF_STR_ALLY_HAS_FLAG,mp_ctf_team_mask(g,team,p),p,0);
            mp_level_mode_msg(r,MP_CTF_STR_ENEMY_HAS_FLAG,mp_ctf_team_mask(g,1-team,-1),p,0);
        }
    }
    if (v->returns[t]!=was->returns[t]) {
        const int p=mp_native_ctf_player(r,v->returners[t]);
        if (p>=0) {   /* ctf_show_touch_return */
            const int team=g->p[p].team;
            mp_level_mode_msg(r,MP_CTF_STR_YOU_RETURNED,1u<<p,p,0);
            mp_level_mode_msg(r,MP_CTF_STR_ALLY_RETURNED,mp_ctf_team_mask(g,team,p),p,0);
            mp_level_mode_msg(r,MP_CTF_STR_ENEMY_RETURNED,mp_ctf_team_mask(g,1-team,-1),p,0);
            mp_level_sound(r,team?MP_CTF_SND_BLUE_RETURNED:MP_CTF_SND_RED_RETURNED);
        } else {   /* ctf_show_untouched_return */
            mp_level_sound(r,t?MP_CTF_SND_BLUE_RETURNED:MP_CTF_SND_RED_RETURNED);
            mp_level_mode_msg(r,MP_CTF_STR_YOUR_FLAG_RETURNED,mp_ctf_team_mask(g,(int)t,-1),0,0);
            mp_level_mode_msg(r,MP_CTF_STR_ENEMY_FLAG_RETURNED,mp_ctf_team_mask(g,1-(int)t,-1),0,0);
        }
    }
    if (v->captures[t]!=was->captures[t]) {   /* ctf_show_capture: t is the scoring team */
        const int p=mp_native_ctf_player(r,v->capturers[t]);
        mp_level_sound(r,t?MP_CTF_SND_BLUE_SCORE:MP_CTF_SND_RED_SCORE);
        if (p>=0) {
            const int a=g->team_score[t],b=g->team_score[1-t];
            mp_level_mode_msg(r,MP_CTF_STR_YOU_SCORED,1u<<p,a,b);
            mp_level_mode_msg(r,MP_CTF_STR_ALLY_SCORED,mp_ctf_team_mask(g,(int)t,p),a,b);
            mp_level_mode_msg(r,MP_CTF_STR_ENEMY_SCORED,mp_ctf_team_mask(g,1-(int)t,-1),b,a);
        }
    }
}
static int mp_native_ctf(void *ctx,const opence_ctf_state_t *v) {
    mp_run_t *r=ctx;
    mp_game_t *g=&r->match.game;
    if (g->v.mode!=MP_MODE_CTF) return 0;
    if (r->last_tick && !v->postgame_state) return 0;   /* #244 G-3, as mp_native_rules: the report is up */
    for (unsigned t=0;t<2;t++) g->team_score[t]=v->score[t];
    if (g->v.ctf_single_flag) {   /* #542 single flag (game_engine_ctf_read_network_state :1700-1730): the flag's slot follows the host's team; a swap says so */
        int moved=0;
        for (unsigned k=0;k<2;k++) {
            const int team=v->flag_team[k];
            if (v->flag_id[k]==-1 || team<0 || team>1 || r->native->flag_id[team]==v->flag_id[k] || r->native->flag_id[1-team]!=v->flag_id[k]) continue;   /* unbound: its bind takes the team */
            mp_native_flag_move(r,(unsigned)(1-team),(unsigned)team); moved=1;
            if (r->native->ctf_seen) {
                mp_level_mode_msg(r,MP_CTF_STR_TIME_EXPIRED,mp_ctf_team_mask(g,0,-1)|mp_ctf_team_mask(g,1,-1),0,0);
                mp_level_sound(r,team==0?MP_CTF_SND_BLUE_TEAM_CTF:MP_CTF_SND_RED_TEAM_CTF);
            }
            mp_level_mode_msg(r,MP_CTF_STR_DEFENSE,mp_ctf_team_mask(g,team,-1),0,0);   /* ctf_single_flag_what_is_up_message :1272-1278 */
            mp_level_mode_msg(r,MP_CTF_STR_OFFENSE,mp_ctf_team_mask(g,1-team,-1),0,0);
        }
        if (!r->native->ctf_seen && !moved) for (unsigned k=0;k<2;k++) if (v->flag_id[k]!=-1 && v->flag_team[k]>=0 && v->flag_team[k]<=1 && r->native->flag_id[v->flag_team[k]]==v->flag_id[k]) {
            mp_level_mode_msg(r,MP_CTF_STR_DEFENSE,mp_ctf_team_mask(g,v->flag_team[k],-1),0,0);   /* the first state: who defends (the host said it at its start) */
            mp_level_mode_msg(r,MP_CTF_STR_OFFENSE,mp_ctf_team_mask(g,1-v->flag_team[k],-1),0,0);
        }
    }
    mp_ctf_t *c=&r->mode_st.ctf;
    for (unsigned t=0;t<2;t++) {
        if (r->native->ctf_seen) mp_native_ctf_show(r,t,v);
        if (!r->native->ctf_seen || v->warning[t]!=r->native->ctf.warning[t]) { c->warn[t]=v->warning[t]; c->warn_ticks[t]=0; }
    }
    r->native->ctf=*v; r->native->ctf_seen=1;
    g->over=v->postgame_state!=0;
    if (g->over && r->native->ready) mp_native_postgame_begin(r);
    return 1;
}
/* #544: the host's King state (game_engine_king_read_network_state, game_engine_king.c:1238-1275): the scores with the sounds a client
 * plays as they pass (king_client_score_sounds :1186-1233), the hill the host moved to (find_hill, the hill_move sound), the end. Who is on
 * the hill and its state are this console's own (mp_native_king_frame). */
static int mp_native_king(void *ctx,const opence_king_state_t *v) {
    mp_run_t *r=ctx;
    mp_game_t *g=&r->match.game;
    if (g->v.mode!=MP_MODE_KING) return 0;
    if (r->last_tick && !v->postgame_state) return 0;   /* #244 G-3, as mp_native_rules: the report is up */
    const int32_t win=g->v.score_to_win;
    uint8_t snd[2*MP_MAX_PLAYERS+1]; unsigned n=0;
    for (unsigned s=0;s<r->native->world.players.count && s<OPENCE_KING_SLOTS;s++) {
        const int gs=mp_native_game_slot(r,s);
        if (gs<0 || gs>=MP_MAX_PLAYERS) continue;
        const int team=g->v.teams?g->p[gs].team:gs;
        if (team<0 || team>=MP_MAX_PLAYERS) return -1;
        const int32_t was=g->team_score[team],now=v->score[s];
        if (r->native->king_seen && now>was && was>=0 && n+3u<=sizeof snd) {   /* a team's members share its score: the first slot moves it, the rest see no change */
            const int blue=g->v.teams && team;
            if (was<win-900 && now>=win-900) snd[n++]=(uint8_t)(g->v.teams?(blue?MP_KING_SND_BLUE_30:MP_KING_SND_RED_30):MP_KING_SND_30_SECONDS);
            if (was<win-1800 && now>=win-1800) snd[n++]=(uint8_t)(g->v.teams?(blue?MP_KING_SND_BLUE_MINUTE:MP_KING_SND_RED_MINUTE):MP_KING_SND_ONE_MINUTE);
            if (now/150>was/150 && now<win) snd[n++]=MP_KING_SND_COUNTDOWN_END;
        }
        g->team_score[team]=now;
    }
    mp_king_t *k=&r->mode_st.king;
    if (v->hill_id!=k->hill_id) {
        k->hill_id=(int16_t)v->hill_id;
        mp_king_find_hill(k,&r->ng);
        if (r->native->king_seen && n<sizeof snd) snd[n++]=MP_KING_SND_HILL_MOVE;
    }
    mp_level_mode_sounds(r,snd,n);
    r->native->king_seen=1;
    g->over=v->postgame_state!=0;
    if (g->over && r->native->ready) mp_native_postgame_begin(r);
    return 1;
}
/* #543: the host's Oddball state (game_engine_oddball_read_network_state, game_engine_oddball.c:1530-1590): the carriers, then the sounds a client
 * plays as the scores pass (oddball_client_score_sounds :1436-1501: a team's last minute and 30 s, a carrier's every 5 s), the host's resets
 * (oddball_show_reset: the hill_move sound; its "ball was reset" line has no text), "play ball" when the host spawns it, the scores, the end. */
static int mp_native_oddball(void *ctx,const opence_oddball_state_t *v) {
    mp_run_t *r=ctx;
    mp_game_t *g=&r->match.game;
    mp_oddball_t *o=&r->mode_st.oddball;
    if (g->v.mode!=MP_MODE_ODDBALL) return 0;
    if (r->last_tick && !v->postgame_state) return 0;   /* #244 G-3, as mp_native_rules: the report is up */
    const int seen=r->native->oddball_seen;
    const int host=mp_native_ctf_player(r,v->owner[0]);
    r->native->ball_host=(int8_t)(host<0 || host>=MP_MAX_PLAYERS?MP_NONE:host);
    mp_native_ball_owner(r);
    const int32_t win=g->v.score_to_win;
    uint8_t snd[3*MP_MAX_PLAYERS+3]; unsigned n=0;
    for (unsigned s=0;s<r->native->world.players.count && s<OPENCE_KING_SLOTS;s++) {
        const int gs=mp_native_game_slot(r,s);
        if (gs<0 || gs>=MP_MAX_PLAYERS) continue;
        const int team=g->v.teams?g->p[gs].team:gs;
        if (team<0 || team>=MP_MAX_PLAYERS) return -1;
        const int32_t was=g->team_score[team],now=v->team_score[s];
        if (seen && now>was && was>=0 && n+2u<=sizeof snd) {   /* a team's members share its score: the first slot moves it, the rest see no change */
            const int blue=g->v.teams && team;
            if (was<win-900 && now>=win-900) snd[n++]=(uint8_t)(g->v.teams?(blue?MP_ODDBALL_SND_BLUE_30:MP_ODDBALL_SND_RED_30):MP_ODDBALL_SND_30_SECONDS);
            if (was<win-1800 && now>=win-1800) snd[n++]=(uint8_t)(g->v.teams?(blue?MP_ODDBALL_SND_BLUE_MINUTE:MP_ODDBALL_SND_RED_MINUTE):MP_ODDBALL_SND_ONE_MINUTE);
        }
        g->team_score[team]=now;
        const int32_t had=g->p[gs].score,has=v->individual_score[s];
        if (seen && has>had && had>=0 && has/MP_ODDBALL_WARNING_TICKS>had/MP_ODDBALL_WARNING_TICKS && has<win && mp_oddball_held(o,gs) && n<sizeof snd)
            snd[n++]=MP_ODDBALL_SND_COUNTDOWN_END;
        g->p[gs].score=has;
    }
    if (seen) {
        const unsigned resets=(uint8_t)(v->resets-r->native->ball_resets);
        for (unsigned k=0;k<resets && k<2u && n<sizeof snd;k++) snd[n++]=MP_ODDBALL_SND_HILL_MOVE;   /* one ball: the reset sound (ODDBALL_MAXIMUM_BALLS_FOR_RESET_SOUND) */
        if (o->timer[0]>0 && v->spawn_timer[0]==0 && n<sizeof snd) snd[n++]=MP_ODDBALL_SND_PLAY_BALL;
    }
    o->timer[0]=(int16_t)(v->spawn_timer[0]>32767?32767:v->spawn_timer[0]);
    r->native->ball_resets=v->resets;
    mp_level_mode_sounds(r,snd,n);
    r->native->oddball_seen=1;
    g->over=v->postgame_state!=0;
    if (g->over && r->native->ready) mp_native_postgame_begin(r);
    return 1;
}
/* #545: the host's Race state (game_engine_race_read_network_state, game_engine_race.c:1686-1745): each player's flags, laps and lap times, the
 * rally flag and the team laps; then, as a Chupathingy client shows the host's events: any player's touch the countdown sound, any player's lap
 * race_show_lap (game_engine_race.c:624: the countdown end sound, the lap's line to the player, his allies and his enemies; a rally's enemy reads
 * the lap line there), a new best lap's line to the player; one of each sound a state. Then the end. The host's flag index is the netgame flag's
 * team_index; this console's slots keep that order (mp_race_load_rules), mapped once. */
static uint8_t mp_native_race_slot(const mp_run_t *r,int32_t f) { return f>=0 && f<32?r->native->race_slot[f]:0xFFu; }
static int mp_native_race(void *ctx,const opence_race_state_t *v) {
    mp_run_t *r=ctx;
    mp_game_t *g=&r->match.game;
    mp_race_t *rc=&r->mode_st.race;
    if (g->v.mode!=MP_MODE_RACE) return 0;
    if (r->last_tick && !v->postgame_state) return 0;   /* #244 G-3, as mp_native_rules: the report is up */
    const int seen=r->native->race_seen;
    if (!seen) {   /* a flag's own team_index; a duplicate index is not mapped (race_flags_make_unique moves it, and marks the wrong bit): the host's
                    * touches of it are not drawn (the next-flag marker skips it), the laps and scores still come whole from the host */
        memset(r->native->race_slot,0xFF,sizeof r->native->race_slot);
        unsigned dups=0;
        for (int s=0;s<rc->nflags;s++) {
            const int i=rc->slot_index[s],u=r->ng.flag[i].usage;
            int dup=0;
            for (int j=0;j<i;j++) dup|=r->ng.flag[j].type==MP_RACE_FLAG_TRACK && r->ng.flag[j].usage==u;
            if (!dup && u>=0 && u<32) r->native->race_slot[u]=(uint8_t)s; else dups++;
        }
        if (dups && serial_verbose) printf("XPRACE flags=%u unmapped=%u (a duplicate flag index)\n",(unsigned)rc->nflags,dups);   /* once a match */
    }
    rc->rally_slot=mp_native_race_slot(r,v->rally_flag);
    const int rally=rc->type==MP_RACE_RALLY;
    uint8_t snd[2]; unsigned n=0, touched=0, lapped=0;
    for (unsigned s=0;s<r->native->world.players.count && s<OPENCE_KING_SLOTS;s++) {
        const int gs=mp_native_game_slot(r,s);
        if (gs<0 || gs>=MP_MAX_PLAYERS) continue;
        const int team=g->v.teams?g->p[gs].team:gs;
        if (team<0 || team>=MP_MAX_PLAYERS) return -1;
        uint32_t bits=0;
        for (int f=0;f<32;f++) if (v->lap_bits[s]>>f&1u) { const uint8_t k=r->native->race_slot[f]; if (k!=0xFFu) bits|=1u<<k; }
        const int laps=v->laps_completed[s],lap=seen && laps>rc->laps[gs];
        const int secs=v->last_lap_time[s]*10/3>32767?32767:v->last_lap_time[s]*10/3;   /* hundredths of a second, as mp_race_complete_lap */
        touched|=seen && v->touches[s]!=r->native->race_touches[s];
        if (lap) {
            lapped=1;
            mp_level_mode_msg(r,rally?MP_RACE_STR_YOU_FLAG:MP_RACE_STR_YOU_LAP,1u<<gs,laps,secs);
            mp_level_mode_msg(r,rally?MP_RACE_STR_ALLY_FLAG:MP_RACE_STR_ALLY_LAP,mp_race_mates(g,gs),laps,secs);
            mp_level_mode_msg(r,MP_RACE_STR_ENEMY_LAP,mp_race_enemies(g,gs),laps,secs);
        }
        if (gs==0 && seen && v->best_laps[s]!=r->native->race_best) mp_level_mode_msg(r,MP_RACE_STR_BEST_LAP,1u,laps,secs);
        r->native->race_touches[s]=v->touches[s];
        if (gs==0) r->native->race_best=v->best_laps[s];
        rc->first[gs]=mp_native_race_slot(r,v->first_flag[s]); rc->bits[gs]=bits;
        rc->laps[gs]=(uint16_t)laps; rc->last_lap[gs]=v->last_lap_time[s]; rc->best_lap[gs]=v->best_lap_time[s];
        rc->team_laps[team]=(uint16_t)(v->team_laps[s]>65535?65535:v->team_laps[s]);
        if (g->v.teams) g->team_score[team]=rc->team_laps[team];
    }
    if (touched) snd[n++]=MP_RACE_SND_COUNTDOWN_TIMER;
    if (lapped) snd[n++]=MP_RACE_SND_COUNTDOWN_END;
    mp_race_mirror(rc,g);
    mp_level_mode_sounds(r,snd,n);
    r->native->race_seen=1;
    g->over=v->postgame_state!=0;
    if (g->over && r->native->ready) mp_native_postgame_begin(r);
    return 1;
}
/* #542: who holds each flag: the unit whose inventory names it (its player), dropped from a unit whose inventory no longer does */
static void mp_native_held(void *ctx,const opence_inventory_t *v) {
    mp_run_t *r=ctx;
    if (r->native->ball_tag!=UINT32_MAX) {   /* #543: this console's player carries the ball its own hands hold (oddball_engine_player_update) */
        const opence_world_object_t *u=opence_world_find(&r->native->world,v->unit_id);
        if (!u || u->kind!=OPENCE_WORLD_BIPED || u->owner!=r->native->world.players.roster[r->native->world.players.local_slot]) return;
        int holds=0;
        for (unsigned i=0;i<4;i++) holds|=r->native->ball_id!=-1 && v->weapon_ids[i]==r->native->ball_id;
        r->native->ball_local=(uint8_t)holds;
        mp_native_ball_owner(r);
        return;
    }
    if (r->native->flag_tag==UINT32_MAX) return;
    const opence_world_object_t *u=opence_world_find(&r->native->world,v->unit_id);
    if (!u || u->kind!=OPENCE_WORLD_BIPED) return;
    for (unsigned t=0;t<2;t++) {
        int holds=0;
        for (unsigned i=0;i<4;i++) holds|=r->native->flag_id[t]!=-1 && v->weapon_ids[i]==r->native->flag_id[t];
        if (holds) r->native->flag_holder[t]=u->owner;
        else if (r->native->flag_holder[t]==u->owner) r->native->flag_holder[t]=255u;
    }
    mp_native_ctf_carriers(r);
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
#if DCE_XP_PC_MAPS
    if (opence_world_pc_family()) return 0;   /* @pc: a PC item id has no Dreamcast twin: no pickup text or sound */
#endif
    const opence_world_definition_t *d=mp_native_definition(r,v->definition_id);
    if (!d) return -1;
    int message=-1,quantity=0; uint32_t sound=WPN_NONE;
    if (v->kind==OPENCE_PICKUP_WEAPON || v->kind==OPENCE_PICKUP_AMMUNITION) {
        if (d->kind!=OPENCE_WORLD_WEAPON) return -1;
        if (d->dce_tag==r->native->flag_tag || d->dce_tag==r->native->ball_tag) return 1;   /* #542/#543: the flag or ball: no weapon kind, no pickup line */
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
#if DCE_XP_PC_MAPS
    /* @pc: the host's damage ids are PC tags with no Dreamcast twin: no replay (health comes in unit state); a kill keeps its feed */
    if (opence_world_pc_family()) { if (v->kind!=OPENCE_DAMAGE_KILL || !target) return 0; goto pc_kill; }
#endif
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
#if DCE_XP_PC_MAPS
pc_kill:
#endif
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
    .damage=mp_native_damage,.fallback_kill=mp_native_fallback_kill,.notice=mp_native_notice,
    .ctf=mp_native_ctf,.held=mp_native_held,.king=mp_native_king,.oddball=mp_native_oddball,.race=mp_native_race
};
