/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_prediction.h"
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "../dce_mem.h"

static int finite32(float f) {
    uint32_t bits;dce_memcpy(&bits,&f,4);return (bits&0x7f800000u)!=0x7f800000u;
}
static int point(const float *p) {
    if(!p)return 0;
    for(unsigned i=0;i<3;i++)if(!finite32(p[i]) || p[i]<-32768 || p[i]>32768)return 0;
    return 1;
}
static int object_id(int32_t id) {
    return id!=-1 && ((uint32_t)id>>16)!=0 && ((uint32_t)id&65535u)<8192u;
}
static int axes(const opence_unit_state_t *u,opence_prediction_pose_t *pose) {
    shz_vec3_t f=shz_vec3_init(u->forward[0]/32767.0f,u->forward[1]/32767.0f,u->forward[2]/32767.0f);
    shz_vec3_t up=shz_vec3_init(u->up[0]/32767.0f,u->up[1]/32767.0f,u->up[2]/32767.0f);
    const float fl=shz_sqrtf(shz_vec3_dot(f,f)),ul=shz_sqrtf(shz_vec3_dot(up,up));
    if(!(fl>.5f && fl<1.5f && ul>.5f && ul<1.5f))return 0;
    f=shz_vec3_scale(f,shz_divf(1,fl));
    const float dot=shz_divf(shz_vec3_dot(f,up),ul);
    if(!(dot>-.1f && dot<.1f))return 0;
    up=shz_vec3_sub(up,shz_vec3_scale(f,dot*ul));
    up=shz_vec3_scale(up,shz_divf(1,shz_sqrtf(shz_vec3_dot(up,up))));
    pose->forward[0]=f.x;pose->forward[1]=f.y;pose->forward[2]=f.z;
    pose->up[0]=up.x;pose->up[1]=up.y;pose->up[2]=up.z;
    for(unsigned i=0;i<3;i++)pose->velocity[i]=u->velocity[i]/1024.0f;
    return 1;
}
void opence_prediction_reset(opence_prediction_t *s) {
    if(!s)return;
    dce_memset(s,0,sizeof *s);s->last_tick=-1;
    for(unsigned i=0;i<OPENCE_PREDICTION_HISTORY;i++)
        s->history[i].tick=s->history[i].unit=s->history[i].elevator=-1;
}
int opence_prediction_note(opence_prediction_t *s,int32_t tick,
        int32_t unit,uint32_t generation,const float pos[3],int32_t elevator) {
    if(!s || tick<0 || (s->clock && tick<=s->last_tick) ||
        (unit==-1 ? (generation!=0 || elevator!=-1) :
            (!object_id(unit) || !generation || !point(pos) || (elevator!=-1 && !object_id(elevator)))))return 0;
    opence_prediction_entry_t *e=&s->history[(uint32_t)tick&63u];
    dce_memset(e,0,sizeof *e);e->tick=tick;e->unit=unit;e->generation=generation;
    e->elevator=elevator;
    if(unit!=-1)dce_memcpy(e->position,pos,12);
    s->last_tick=tick;s->clock=1;s->sent=0;return 1;
}
int opence_prediction_correct(opence_prediction_t *s,int32_t now,
        const opence_unit_state_t *u,uint32_t generation,const float current[3],
        int32_t elevator,opence_prediction_apply_fn apply,void *user) {
    if(!s || !u || now<0 || !generation || !object_id(u->unit_id) || !point(current) ||
        !point(u->position) || !apply || (elevator!=-1 && !object_id(elevator)) ||
        (u->flags&(OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED))!=(OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED) ||
        (u->parts&OPENCE_UNIT_RIDING))return -1;
    opence_prediction_pose_t pose;
    if(!axes(u,&pose))return -1;
    dce_memcpy(pose.position,u->position,12);
    int matched=0;
    if(u->flags&OPENCE_UNIT_PREDICTED) {
        const uint32_t ago=(uint16_t)((uint16_t)now-(uint16_t)u->predicted_tick);
        const int64_t time=(int64_t)now-ago;
        const opence_prediction_entry_t *e=&s->history[(uint32_t)time&63u];
        if(time>=0 && e->tick==time && e->unit==u->unit_id && e->generation==generation) {
            const float age=(float)ago;
            s->round_trip=s->round_trip<=0 ? age : s->round_trip+(age-s->round_trip)/8.0f;
            float error[3];for(unsigned i=0;i<3;i++)error[i]=u->position[i]-e->position[i];
            if(e->elevator!=-1 && e->elevator==elevator &&
                error[0]*error[0]+error[1]*error[1]<=9.0f && error[2]>=-4 && error[2]<=4)error[2]=0;
            if(!(error[0]*error[0]+error[1]*error[1]+error[2]*error[2]>9.0f))return 0;
            for(unsigned i=0;i<3;i++)pose.position[i]=current[i]+error[i];
            matched=1;
        }
    }
    if(!point(pose.position))return -1;
    const shz_vec3_t error=shz_vec3_sub(shz_vec3_init(pose.position[0],pose.position[1],pose.position[2]),
                                      shz_vec3_init(current[0],current[1],current[2]));
    if(!(shz_vec3_dot(error,error)>9.0f))return 0;
    float after[3]={current[0],current[1],current[2]};
    if(apply(user,&pose,after)!=1 || !point(after))return -1;
    if(matched)for(unsigned i=0;i<OPENCE_PREDICTION_HISTORY;i++) {
        opence_prediction_entry_t *e=&s->history[i];
        if(e->unit==u->unit_id && e->generation==generation)
            for(unsigned k=0;k<3;k++)e->position[k]+=after[k]-current[k];
    }
    return 1;
}
size_t opence_prediction_take(opence_prediction_t *s,const opence_unit_state_t *u,
        uint32_t generation,void *frame,size_t cap) {
    if(!s || !u || !frame || !s->clock || s->sent || cap<8 || !generation)return 0;
    const opence_prediction_entry_t *e=&s->history[(uint32_t)s->last_tick&63u];
    if(e->tick!=s->last_tick || e->unit!=u->unit_id || e->generation!=generation ||
        memcmp(e->position,u->position,12))return 0;
    opence_prediction_pose_t pose;if(!axes(u,&pose))return 0;
    uint8_t *out=frame;
    const size_t n=opence_dist_encode_prediction(out+8,cap-8,u);
    if(!n)return 0;
    const size_t bytes=opence_dist_frame(out,cap,OPENCE_DIST_PREDICTION,1,s->last_tick,
                                        out+8,n,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT);
    if(bytes)s->sent=1;
    return bytes;
}
int opence_prediction_pack(int16_t out[3],const float vector[3],float scale) {
    if(!out || !vector || !finite32(scale) || scale<=0)return 0;
    int16_t packed[3];
    for(unsigned i=0;i<3;i++) {
        if(!finite32(vector[i]))return 0;
        const float value=vector[i]*scale;
        /* Multiplication overflow clamps just as native, finite inputs only. */
        const float bounded=value>32767 ? 32767 : value< -32767 ? -32767 : value;
        packed[i]=(int16_t)shz_floorf(bounded+.5f);
    }
    dce_memcpy(out,packed,sizeof packed);return 1;
}
