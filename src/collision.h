/* Collision against the a10 collision BSP (solid-leaf tree: tools/assets/convert_collision.py, bsp/<name>.dcc). */
#ifndef COLLISION_H
#define COLLISION_H

typedef struct {
    float fraction;      /* 0..1 along the move where it stops */
    float normal[3];     /* plane normal at the hit, facing the mover */
} coll_trace_t;

int coll_load(const char *path);                 /* 0 ok */
void coll_free(void);
int coll_loaded(void);

/* Sweep a sphere of `radius` from a to b. Returns 1 when something was hit before b. */
int coll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t);

/* Player body: two spheres, feet at pos and head COLL_HEAD above it. Returns the nearest hit of the two. */
#define COLL_RADIUS 0.2f
#define COLL_HEAD 0.35f
#define COLL_CROUCH_HEAD 0.10f
#define COLL_STEP 0.12f
int coll_trace_body(const float a[3], const float b[3], coll_trace_t *t);
/* head is the upper sphere's height above the feet-sphere centre. */
int coll_trace_body_height(const float a[3], const float b[3], float head, coll_trace_t *t);

/* Move pos by delta, sliding along walls and stepping up small ledges. Returns 1 if it ended blocked by a wall. */
int coll_slide(float pos[3], const float delta[3]);
int coll_slide_height(float pos[3], const float delta[3], float head);

/* Drop by up to `max_drop`. Returns 1 and moves pos onto the floor when one is found, else 0. */
int coll_ground(float pos[3], float max_drop);

#endif
