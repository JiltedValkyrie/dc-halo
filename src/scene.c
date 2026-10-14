/* Original Xbox UI geometry/cameras; fixed-function PowerVR material adaptation. */
#include <kos.h>
#include <math.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scene.h"

typedef struct { float x,y,z,u,v; } vertex_t;
typedef struct { pvr_ptr_t data; uint32_t w,h; } texture_t;
typedef struct {
    uint32_t texture, blend, count, indices_count;
    vertex_t *vertices;
    uint16_t *indices;
    pvr_poly_hdr_t header;
} part_t;
typedef struct { float camera[7], duration, delay; } step_t;

static texture_t textures[16], logo;
static part_t parts[16];
static step_t steps[32];
static uint32_t texture_count, part_count, step_count;
static float current[7], start[7];
static uint64_t step_started;
static unsigned step_index;
static int loaded, timing_started;
static pvr_ptr_t ui_texture;
static uint16_t upload[1024*512] __attribute__((aligned(32)));
static pvr_poly_hdr_t ui_header,logo_header;

static int read_exact(FILE *f, void *data, size_t bytes) {
    return fread(data,1,bytes,f)==bytes;
}

static int read_texture(FILE *f, texture_t *t, unsigned w, unsigned h) {
    if (w<8 || h<8 || w>1024 || h>1024 || (w&(w-1)) || (h&(h-1))) return 0;
    size_t size=w*h*2;
    void *pixels=memalign(32,size);
    if (!pixels) return 0;
    if (!read_exact(f,pixels,size)) { free(pixels); return 0; }
    t->data=pvr_mem_malloc(size);
    if (t->data) {
        t->w=w; t->h=h;
        pvr_txr_load(pixels,t->data,size);
    }
    free(pixels);
    return t->data!=NULL;
}

static void make_header(pvr_poly_hdr_t *h, texture_t *t, int blend) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c,blend ? PVR_LIST_TR_POLY : PVR_LIST_OP_POLY,
        PVR_TXRFMT_ARGB4444|PVR_TXRFMT_NONTWIDDLED,t->w,t->h,t->data,PVR_FILTER_BILINEAR);
    c.gen.culling=PVR_CULLING_NONE;
    if (blend) c.depth.write=PVR_DEPTHWRITE_DISABLE;
    if (blend==1) {
        c.blend.src=PVR_BLEND_ONE; c.blend.dst=PVR_BLEND_ONE;
    } else if (blend==2) {
        c.blend.src=PVR_BLEND_DESTCOLOR; c.blend.dst=PVR_BLEND_ZERO;
    }
    pvr_poly_compile(h,&c);
}

static void unload_scene(void) {
    for (unsigned i=0;i<16;++i) {
        if (textures[i].data) pvr_mem_free(textures[i].data);
        textures[i].data=NULL;
        free(parts[i].vertices); free(parts[i].indices);
        parts[i].vertices=NULL; parts[i].indices=NULL;
    }
    part_count=texture_count=0;
    loaded=0;
}

int scene_init(void) {
    ui_texture=pvr_mem_malloc(sizeof(upload));
    if (!ui_texture) return -1;
    texture_t ui={ui_texture,1024,512};
    make_header(&ui_header,&ui,3);
    FILE *f=fopen("/cd/logo.argb","rb");
    if (f) {
        if (read_texture(f,&logo,512,256)) make_header(&logo_header,&logo,3);
        fclose(f);
    }
    f=fopen("/cd/scene.bin","rb");
    if (!f) return 0;
    uint32_t header[4];
    if (!read_exact(f,header,sizeof(header)) || memcmp(header,"DCS1",4) ||
        !header[1] || header[1]>16 || !header[2] || header[2]>16 ||
        !header[3] || header[3]>32) goto bad;
    texture_count=header[1]; part_count=header[2]; step_count=header[3];
    if (!read_exact(f,current,sizeof(current)) ||
        !read_exact(f,steps,step_count*sizeof(step_t))) goto bad;
    for (unsigned i=0;i<step_count;++i) {
        if (!isfinite(steps[i].duration) || !isfinite(steps[i].delay) ||
            steps[i].duration<=0 || steps[i].delay<=0) goto bad;
        for (int j=0;j<7;++j) if (!isfinite(steps[i].camera[j])) goto bad;
    }
    memcpy(start,current,sizeof(start));
    for (unsigned i=0;i<texture_count;++i) {
        uint32_t dim[2];
        if (!read_exact(f,dim,sizeof(dim)) || !read_texture(f,&textures[i],dim[0],dim[1])) goto bad;
    }
    for (unsigned i=0;i<part_count;++i) {
        part_t *p=&parts[i];
        uint32_t values[4];
        if (!read_exact(f,values,sizeof(values))) goto bad;
        p->texture=values[0]; p->blend=values[1]; p->count=values[2]; p->indices_count=values[3];
        if (p->texture>=texture_count || p->blend>3 || !p->count || p->count>20000 ||
            p->indices_count>120000 || p->indices_count%3) goto bad;
        p->vertices=malloc(p->count*sizeof(vertex_t));
        p->indices=malloc(p->indices_count*sizeof(uint16_t));
        if (!p->vertices || !p->indices || !read_exact(f,p->vertices,p->count*sizeof(vertex_t)) ||
            !read_exact(f,p->indices,p->indices_count*sizeof(uint16_t))) goto bad;
        for (unsigned j=0;j<p->indices_count;++j) if (p->indices[j]>=p->count) goto bad;
        make_header(&p->header,&textures[p->texture],p->blend);
    }
    fclose(f);
    loaded=1;
    return 0;
bad:
    fclose(f);
    unload_scene();
    return 0;
}

void scene_shutdown(void) {
    /* Frees every PVR texture so a level can use the VRAM; scene_init() brings the menu back. */
    unload_scene();
    if (logo.data) pvr_mem_free(logo.data);
    logo.data=NULL;
    if (ui_texture) pvr_mem_free(ui_texture);
    ui_texture=NULL;
    timing_started=0; step_index=0;
}

int scene_ready(void) { return loaded; }
int scene_logo_ready(void) { return logo.data!=NULL; }

static float angle_delta(float a, float b) {
    float d=b-a;
    while (d>3.14159265f) d-=6.2831853f;
    while (d<-3.14159265f) d+=6.2831853f;
    return d;
}

static void update_camera(uint64_t now) {
    if (!timing_started) { step_started=now; timing_started=1; }
    float elapsed=(now-step_started)*0.001f;
    step_t *step=&steps[step_index];
    while (elapsed>=step->delay) {
        float t=fminf(1,step->delay/step->duration);
        t=t*t*(3-2*t);
        for (int i=0;i<7;++i) {
            float d=(i>=3 && i<=5) ? angle_delta(start[i],step->camera[i]) : step->camera[i]-start[i];
            start[i]+=d*t;
        }
        step_started+=(uint64_t)(step->delay*1000);
        step_index=(step_index+1)%step_count;
        step=&steps[step_index];
        elapsed=(now-step_started)*0.001f;
    }
    float t=fminf(1,elapsed/step->duration);
    t=t*t*(3-2*t);
    for (int i=0;i<7;++i) {
        float d=(i>=3 && i<=5) ? angle_delta(start[i],step->camera[i]) : step->camera[i]-start[i];
        current[i]=start[i]+d*t;
    }
}

static float right_axis[3],up_axis[3],forward_axis[3],focal;
static vertex_t camera_vertex(vertex_t v) {
    float p[3]={v.x-current[0],v.y-current[1],v.z-current[2]};
    vertex_t out={0,0,0,v.u,v.v};
    for (int k=0;k<3;++k) {
        out.x+=p[k]*right_axis[k];out.y+=p[k]*up_axis[k];out.z+=p[k]*forward_axis[k];
    }
    return out;
}

static vertex_t intersection(vertex_t a,vertex_t b) {
    float t=(0.05f-a.z)/(b.z-a.z);
    vertex_t v={a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,0.05f,
                a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t};
    return v;
}

static void triangle(vertex_t *v,int blend) {
    pvr_vertex_t out;
    out.argb=0xffffffff;out.oargb=0;
    for (int i=0;i<3;++i) {
        float inv=1/v[i].z;
        out.flags=i==2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out.x=320+v[i].x*inv*focal;
        out.y=240-v[i].y*inv*focal;
        out.z=inv*(blend==2 ? 1.0001f : 1);
        out.u=v[i].u;out.v=v[i].v;
        pvr_prim(&out,sizeof(out));
    }
}

static void draw_part(part_t *p) {
    pvr_prim(&p->header,sizeof(p->header));
    for (unsigned i=0;i<p->indices_count;i+=3) {
        vertex_t input[3],clipped[4];
        for (int j=0;j<3;++j) input[j]=camera_vertex(p->vertices[p->indices[i+j]]);
        int count=0;
        vertex_t last=input[2];
        for (int j=0;j<3;++j) {
            vertex_t cur=input[j];
            if ((cur.z>=0.05f)!=(last.z>=0.05f)) clipped[count++]=intersection(last,cur);
            if (cur.z>=0.05f) clipped[count++]=cur;
            last=cur;
        }
        if (count>=3) triangle(clipped,p->blend);
        if (count==4) {
            vertex_t second[3]={clipped[0],clipped[2],clipped[3]};
            triangle(second,p->blend);
        }
    }
}

static void quad(pvr_poly_hdr_t *header,float x,float y,float w,float h,float u,float v,float z) {
    pvr_vertex_t p={0};
    p.argb=0xffffffff;p.z=z;
    pvr_prim(header,sizeof(*header));
    p.flags=PVR_CMD_VERTEX;p.x=x;p.y=y;p.u=0;p.v=0;pvr_prim(&p,sizeof(p));
    p.x=x+w;p.u=u;pvr_prim(&p,sizeof(p));
    p.x=x;p.y=y+h;p.u=0;p.v=v;pvr_prim(&p,sizeof(p));
    p.flags=PVR_CMD_VERTEX_EOL;p.x=x+w;p.u=u;pvr_prim(&p,sizeof(p));
}

void scene_render(const uint16_t *ui,int compact_logo,uint64_t now) {
    pvr_wait_ready();
    for (int y=0;y<480;++y) memcpy(upload+y*1024,ui+y*640,640*2);
    pvr_txr_load(upload,ui_texture,sizeof(upload));
    if (loaded) {
        update_camera(now);
        float cy=cosf(current[3]),sy=sinf(current[3]),cp=cosf(current[4]),sp=sinf(current[4]);
        float cr=cosf(current[5]),sr=sinf(current[5]);
        float r[3]={sy,-cy,0},u[3]={-sp*cy,-sp*sy,cp};
        forward_axis[0]=cp*cy;forward_axis[1]=cp*sy;forward_axis[2]=sp;
        for (int k=0;k<3;++k) {right_axis[k]=r[k]*cr+u[k]*sr;up_axis[k]=u[k]*cr-r[k]*sr;}
        focal=320/tanf(current[6]*0.5f);
    }
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (loaded) for (unsigned i=0;i<part_count;++i) if (!parts[i].blend) draw_part(&parts[i]);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (loaded) for (unsigned i=0;i<part_count;++i) if (parts[i].blend) draw_part(&parts[i]);
    if (logo.data) quad(&logo_header,52,compact_logo ? 16 : 55,compact_logo ? 260 : 400,
                        compact_logo ? 104 : 160,1,1,900);
    quad(&ui_header,0,0,640,480,640.0f/1024,480.0f/512,1000);
    pvr_list_finish();
    pvr_scene_finish();
}
