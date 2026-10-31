/* Positioned-sound maths shared by the loop modules (ambient.c, vehsound.c). One copy of the OpenCE laws, SH4ZAM for the vector work.
 * Static so each module keeps its own out-of-line copies (the noinline keeps the SH4 compiler from building one long vector expression
 * chain). docs/archive/audio/AUDIO.md, "Ambient" and "Vehicle sound". */
#ifndef HALO_SNDMATH_H
#define HALO_SNDMATH_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

__attribute__((noinline, unused)) static float distance3(const float a[3], const float b[3]) {
    return shz_vec3_distance(shz_vec3_init(a[0], a[1], a[2]), shz_vec3_init(b[0], b[1], b[2]));
}
/* DirectSound 3D rolloff with the snd's minimum distance (sound_manager.c :3606-3611): 1 inside, min/d outside. */
__attribute__((noinline, unused)) static float distance_law(float d, float minimum) {
    if (d <= minimum || d <= 1.0e-4f)
        return 1.0f;
    return minimum * shz_invf(d);
}
/* sound_manager.c :3616-3640 stereo pan / dsound_sdl.c spatialize (the mono 3D path): -y/horizontal of the listener-space position =
 * the horizontal direction against the right vector, shrunk by d / minimum inside the minimum distance, times 0.75; 0..255 with 128
 * centred. The horizontal is the world horizontal here, OpenCE's is side + ahead in the (pitched) listener frame: the same for a
 * level view. */
__attribute__((noinline, unused)) static int pan_toward(const float cam[3], const float right[3], const float pos[3], float minimum) {
    shz_vec2_t dir = shz_vec2_init(pos[0] - cam[0], pos[1] - cam[1]);
    float h2 = shz_vec2_magnitude_sqr(dir);
    if (h2 < 1.0e-8f)
        return 128;
    float s = shz_vec2_dot(dir, shz_vec2_init(right[0], right[1])) * shz_inv_sqrtf_fsrra(h2);
    s = shz_clampf(s, -1.0f, 1.0f);
    float d = distance3(cam, pos);
    if (minimum > 0.0f && d < minimum)
        s *= d * shz_invf(minimum);
    return 128 + (int)(127.0f * 0.75f * s);
}
__attribute__((unused)) static float approach(float v, float goal, float step) {
    if (goal > v) return goal - v <= step ? goal : v + step;
    return v - goal <= step ? goal : v - step;
}
__attribute__((unused)) static int to_volume(float gain) {
    int v = (int)(255.0f * gain + 0.5f);
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

#endif
