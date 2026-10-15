#ifndef HALO_DEVICES_H
#define HALO_DEVICES_H
#include <stdint.h>
#define DEVICE_MAX 256
#define DEVICE_NAMES 512
typedef struct {
    uint16_t id;
    float pos[3], rotation[9], lo[3], hi[3], world_lo[3], world_hi[3];
} device_box_t;
typedef struct {
    float position[DEVICE_NAMES], target[DEVICE_NAMES], power[DEVICE_NAMES];
    uint8_t known[DEVICE_NAMES], automatic[DEVICE_NAMES];
    device_box_t boxes[DEVICE_MAX];
    unsigned count;
} devices_t;
void devices_init(devices_t *d);
void devices_clear_area(devices_t *d);
int devices_add(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const float lo[3], const float hi[3]);
void devices_set_position(devices_t *d, unsigned id, float value, int immediate);
void devices_set_power(devices_t *d, unsigned id, float value);
void devices_update(devices_t *d, float dt, const float eye[3]);
/* Expanded oriented box sweep. Returns fraction, writes world normal on a hit. */
float devices_trace(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]);
#endif
