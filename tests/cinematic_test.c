#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/cinematic.h"

int main(int argc, char **argv) {
    assert(argc >= 2);
    if (argc == 3 && !strcmp(argv[2], "reject")) {
        assert(cinematic_load(argv[1]) == -1);
        assert(cinematic_start(0) == -1);
        return 0;
    }
    assert(cinematic_load(argv[1]) == 0);
    if (argc == 3 && !strcmp(argv[2], "recording")) {
        assert(cinematic_start(0) == 0);
        assert(cinematic_frame()->actor_count == 1);
        assert(cinematic_frame()->actors[0].recording_token == 1);
        assert(cinematic_update(3.0f / 30.0f) == 1);
        assert(cinematic_frame()->actors[0].recording_token == 2);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_frame()->actor_count == 1);
        assert(cinematic_update(2.0f / 30.0f) == 1);
        assert(cinematic_frame()->actor_count == 0);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "beautify")) {
        uint32_t stars[4] = {0};
        assert(cinematic_movie_star_models(0, stars, 4) == 2);
        assert(stars[0] == 42 && stars[1] == 43);
        assert(cinematic_start(0) == 0);
        assert(cinematic_frame()->actors[0].movie_star == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_frame()->actor_count == 2);
        assert(cinematic_frame()->actors[1].movie_star == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_frame()->actors[0].movie_star == 0);
        cinematic_unload();
        return 0;
    }
    if(argc==3 && !strcmp(argv[2],"stall")) {
        assert(cinematic_start(0)==0);
        assert(cinematic_update(8.1f)==1);
        assert(fabsf(cinematic_frame()->elapsed-8.1f)<.001f);
        assert(cinematic_frame()->actor_count==0);
        assert(cinematic_update(1000000.0f)==0);
        assert(fabsf(cinematic_frame()->elapsed-10.0f)<.001f);
        cinematic_unload();
        return 0;
    }
    if (argc == 2) {
        uint32_t tags[4];
        assert(cinematic_sfx_tags(0, tags, 4) == 0);
        assert(cinematic_scene_sfx_tags(0, tags, 4) == 0);
        assert(cinematic_model_tags(0, 0, tags, 4) == 1 && tags[0] == 42);
        assert(cinematic_model_tags(0, 1, tags, 4) == 1 && tags[0] == 42);
        assert(cinematic_start(0) == 0);
        const cinematic_frame_t *f = cinematic_frame();
        assert(f->actor_count == 1 && f->actors[0].model_tag == 42 && f->actors[0].variant == 100);
        assert(f->actors[0].animation_index == 3 && f->actors[0].animation_start == 0);
        cinematic_event_t audio;
        assert(cinematic_pop_event(&audio) && audio.type == CINEMATIC_SOUND && audio.tag == 12);
        assert(!cinematic_pop_event(&audio));
        cinematic_update(0.25f); cinematic_update(0.25f);
        f = cinematic_frame();
        assert(fabsf(f->eye[0] - 5) < 0.001f);
        assert(fabsf(fabsf(f->yaw) - 3.14159265f) < 0.01f); /* short path over +/-pi */
        assert(f->actor_count == 1 && f->actors[0].position[0] == 7 && f->actors[0].scale == 2);
        assert(f->actors[0].animation_index == 3); /* survives BSP/camera transitions */
        cinematic_update(0.1f);
        assert(cinematic_frame()->actors[0].animation_index == -1); /* explicit source stop */
        cinematic_stop();
        assert(!cinematic_frame()->actor_count && !cinematic_pop_event(&audio));
        assert(cinematic_start(0) == 0 && cinematic_frame()->actors[0].scale == 1);
        assert(cinematic_frame()->actors[0].variant == 100);   /* CREATE resets, VARIANT follows it */
        while (cinematic_pop_event(&audio)) {}
        for (int i = 0; i < 4; ++i) cinematic_update(0.25f);
        assert(!cinematic_frame()->actor_count && cinematic_update(0) == 0);
    } else {
        uint32_t tags[32];
        assert(cinematic_sfx_tags(1, tags, 32) > 0);
        assert(cinematic_sfx_tags(7, tags, 32) == 0);
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(8.0f) == 1);
        assert(cinematic_frame()->motion_elapsed == 0);
        assert(cinematic_update(1.0f) == 1);
        assert(fabsf(cinematic_frame()->motion_elapsed - 1.0f) < .001f);
        assert(cinematic_update(440.0f / 30.0f - 9.0f) == 1);
        int halo_alive = 0;
        for (uint32_t a = 0; a < cinematic_frame()->actor_count; ++a)
            halo_alive |= cinematic_frame()->actors[a].object_index == 332;
        assert(halo_alive);
        assert(cinematic_update(240.0f / 30.0f + .1f) == 1);
        halo_alive = 0;
        for (uint32_t a = 0; a < cinematic_frame()->actor_count; ++a)
            halo_alive |= cinematic_frame()->actors[a].object_index == 332;
        assert(!halo_alive);
        cinematic_stop();
        for (unsigned scene = 0; scene < 3; ++scene) {
            assert(cinematic_start(scene) == 0);
            unsigned audio_count = 0, max_actors = 0;
            int status = 1;
            for (unsigned tick = 0; status == 1 && tick < 40000; ++tick) {
                cinematic_event_t audio;
                while (cinematic_pop_event(&audio)) ++audio_count;
                const cinematic_frame_t *f = cinematic_frame();
                if (f->actor_count > max_actors) max_actors = f->actor_count;
                assert(f->fov > 0.05f && f->bsp < 9 && f->actor_count <= CINEMATIC_MAX_ACTORS);
                uint32_t available[CINEMATIC_MAX_ACTORS];
                size_t count = cinematic_model_tags(scene, f->bsp, available, CINEMATIC_MAX_ACTORS);
                for (uint32_t a = 0; a < f->actor_count; ++a) {
                    size_t j = 0;
                    while (j < count && available[j] != f->actors[a].model_tag) ++j;
                    assert(j < count); /* every carried actor is resident at this BSP boundary */
                }
                status = cinematic_update(1.0f / 30);
            }
            assert(status == 0 && audio_count > 0 && max_actors > 0);
            printf("scene %u source playback: %u audio events, %u peak actors\n", scene, audio_count, max_actors);
        }
    }
    assert(cinematic_start(3) == -1 && !cinematic_frame()->actor_count);
    cinematic_unload(); cinematic_unload();
    assert(cinematic_start(0) == -1);
    puts("cinematic timeline, skip/restart and camera interpolation checks passed");
    return 0;
}
