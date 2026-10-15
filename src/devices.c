#include "devices.h"
#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
void devices_init(devices_t *d) {
    memset(d, 0, sizeof(*d));
    for (unsigned i=0;i<DEVICE_NAMES;i++) { d->power[i]=1; d->automatic[i]=1; }
}
void devices_clear_area(devices_t *d) { d->count=0; }
int devices_add(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const float lo[3], const float hi[3]) {
    if(id>=DEVICE_NAMES || d->count>=DEVICE_MAX) return -1;
    device_box_t *b=&d->boxes[d->count++]; b->id=(uint16_t)id;
    memcpy(b->pos,pos,12); memcpy(b->rotation,rotation,36); memcpy(b->lo,lo,12); memcpy(b->hi,hi,12);
    for(int k=0;k<3;k++) {
        float center=pos[k],extent=0;
        for(int j=0;j<3;j++) {
            center+=rotation[k*3+j]*(lo[j]+hi[j])*.5f;
            extent+=fabsf(rotation[k*3+j])*(hi[j]-lo[j])*.5f;
        }
        b->world_lo[k]=center-extent;b->world_hi[k]=center+extent;
    }
    b->model=NULL;
    d->known[id]=1;
    return 0;
}
int devices_add_model(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const float lo[3], const float hi[3],
                      const coll_model_t *model, const float to_node[12]) {
    if(devices_add(d,id,pos,rotation,lo,hi)) return -1;
    device_box_t *b=&d->boxes[d->count-1];
    b->model=model; memcpy(b->to_node,to_node,sizeof(b->to_node));
    return 0;
}
void devices_set_position(devices_t *d, unsigned id, float v, int immediate) {
    if(id>=DEVICE_NAMES) return;
    d->known[id]=1; d->target[id]=clamp01(v);
    if(immediate) d->position[id]=d->target[id];
}
void devices_set_power(devices_t *d, unsigned id, float v) {
    if(id<DEVICE_NAMES) { d->known[id]=1; d->power[id]=clamp01(v); }
}
void devices_update(devices_t *d, float dt, const float eye[3]) {
    if(!(dt>0)) return;
    if(dt>.1f) dt=.1f;
    for(unsigned i=0;i<d->count;i++) {
        const device_box_t *b=&d->boxes[i]; unsigned id=b->id;
        if(d->automatic[id] && d->power[id]>0) {
            float distance_sq=shz_vec3_distance_sqr(shz_vec3_init(eye[0],eye[1],eye[2]),
                                                     shz_vec3_init(b->pos[0],b->pos[1],b->pos[2]));
            d->target[id]=distance_sq<2.25f ? 1 : 0;
        }
        float delta=d->target[id]-d->position[id], step=dt*2.0f*d->power[id];
        d->position[id]+=delta>step?step:delta< -step?-step:delta;
    }
}
float devices_trace(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]) {
    float best=1;
    for(unsigned i=0;i<d->count;i++) {
        const device_box_t *box=&d->boxes[i];
        if(d->position[box->id]>=.9f) continue;
        int outside=0;
        for(int k=0;k<3;k++) if((a[k]<box->world_lo[k]-radius && b[k]<box->world_lo[k]-radius) ||
                               (a[k]>box->world_hi[k]+radius && b[k]>box->world_hi[k]+radius)) { outside=1;break; }
        if(outside) continue;
        float p[3],v[3];
        for(int k=0;k<3;k++) {
            p[k]=v[k]=0;
            for(int j=0;j<3;j++) {
                p[k]+=(a[j]-box->pos[j])*box->rotation[j*3+k];
                v[k]+=(b[j]-a[j])*box->rotation[j*3+k];
            }
        }
        if(box->model) {   /* OpenCE collision model: sweep the sphere through the node's own tree */
            float na[3],nb[3];
            shz_vec4_t from=shz_vec4_init(p[0],p[1],p[2],1.0f),to=shz_vec4_init(p[0]+v[0],p[1]+v[1],p[2]+v[2],1.0f);
            for(int r=0;r<3;r++) {   /* row r of the 3x4 . (x y z 1): one FIPR each */
                shz_vec4_t row=shz_vec4_init(box->to_node[r*4],box->to_node[r*4+1],box->to_node[r*4+2],box->to_node[r*4+3]);
                na[r]=shz_vec4_dot(row,from);
                nb[r]=shz_vec4_dot(row,to);
            }
            coll_trace_t t;
            if(coll_model_trace(box->model,na,nb,radius,&t) && t.fraction<best) {
                best=t.fraction;
                shz_vec3_t node_n=shz_vec3_init(t.normal[0],t.normal[1],t.normal[2]),model_n;   /* node -> model space is the rotation's transpose */
                float mn[3];
                for(int j=0;j<3;j++) mn[j]=shz_vec3_dot(shz_vec3_init(box->to_node[j],box->to_node[4+j],box->to_node[8+j]),node_n);
                model_n=shz_vec3_init(mn[0],mn[1],mn[2]);
                for(int k=0;k<3;k++) normal[k]=shz_vec3_dot(shz_vec3_init(box->rotation[k*3],box->rotation[k*3+1],box->rotation[k*3+2]),model_n);
            }
            continue;
        }
        float enter=0,leave=1,sgn=0; int axis=-1,miss=0,inside=1;
        for(int k=0;k<3;k++) {
            float lo=box->lo[k]-radius,hi=box->hi[k]+radius;
            if(p[k]<lo || p[k]>hi) inside=0;
            if(fabsf(v[k])<1e-8f) { if(p[k]<lo || p[k]>hi) miss=1; continue; }
            float inv=copysignf(shz_invf(fabsf(v[k])),v[k]);
            float t0=(lo-p[k])*inv,t1=(hi-p[k])*inv,sign=-1;
            if(t0>t1) { float swap=t0;t0=t1;t1=swap;sign=1; }
            if(t0>enter) { enter=t0;axis=k;sgn=sign; }
            if(t1<leave) leave=t1;
            if(enter>leave) miss=1;
        }
        /* Let a player already inside a closing door escape instead of trapping them. */
        if(inside || miss || axis<0 || leave<0 || enter<0 || enter>=best) continue;
        best=enter>.001f?enter-.001f:0;
        for(int k=0;k<3;k++) normal[k]=box->rotation[k*3+axis]*sgn;
    }
    return best;
}
