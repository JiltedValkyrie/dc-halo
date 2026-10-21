/* Oracle API for tests/bipmove_test.c: see tests/bipmove_oracle.c. */
#ifndef BIPMOVE_ORACLE_H
#define BIPMOVE_ORACLE_H
typedef struct { float normal[3], d, t, point[3]; int surface; unsigned char flags; } ora_hit_t;
typedef struct { unsigned long calls, b3_visits, leaves, b2refs, b2_visits, surf_tests, surf_edges, f_sphere, f_cyl, f_prism, q_vertex, q_edge, q_surface, feature_tests, mp_iter; } ora_stats_t;
extern ora_stats_t ora_stats;
int ora_load(const char *path);   /* OCEB dump of an sbsp collision bsp */
int ora_move_pill(const float *position, const float *velocity, float height, float radius, float *clipped_position, float *clipped_velocity, int max_c, ora_hit_t *hits);
float ora_depth(const float *base, float height, float radius, float *normal_out);
float ora_bruteforce_depth(const float *p, float radius);
int ora_point_solid(const float *p);
#endif
