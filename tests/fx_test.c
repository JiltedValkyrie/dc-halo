/* gcc -std=gnu17 -Wall -Wextra -Isrc tests/fx_test.c src/fx.c -lm */
#include <math.h>
#include <stdio.h>

#include "fx.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    fx_t fx;
    const float origin[3] = { 1, 2, 3 }, up[3] = { 0, 0, 1 };

    fx_init(&fx);
    CHECK(fx_live(&fx) == 0, "fresh pool empty");

    fx_muzzle(&fx, origin, 0);
    CHECK(fx_live(&fx) == 2, "muzzle spawns flash + smoke, got %u", fx_live(&fx));
    fx_update(&fx, 0.1f);
    CHECK(fx_live(&fx) == 1, "flash gone after 0.1 s, smoke stays, got %u", fx_live(&fx));
    fx_update(&fx, 1.0f);
    CHECK(fx_live(&fx) == 0, "all dead after 1.1 s");

    fx_impact(&fx, origin, up);
    CHECK(fx_live(&fx) == 5, "impact spawns 4 sparks + puff, got %u", fx_live(&fx));
    CHECK(fx_decal_live(&fx) == 1, "impact stamps one scorch, got %u", fx_decal_live(&fx));
    CHECK(fx.d[(fx.decal_next + fx.decal_cap - 1) % fx.decal_cap].radius < 0.06f, "bullet scorch tiny");
    unsigned spark = (fx.next + FX_MAX - 5) % FX_MAX;   /* first of the five just spawned */
    float z0 = fx.p[spark].pos[2];
    fx_update(&fx, 0.05f);
    CHECK(fx.p[spark].pos[2] > z0, "spark flies along the normal");
    for (int i = 0; i < 40; i++)
        fx_update(&fx, 0.05f);
    CHECK(fx_live(&fx) == 0, "impact fully expires");

    fx_explosion(&fx, origin, 2.5f);
    CHECK(fx_live(&fx) == 13, "explosion = flash + 6 fire + 6 smoke, got %u", fx_live(&fx));
    CHECK(fx_decal_live(&fx) >= 1, "explosion stamps a scorch");
    {
        const fx_decal_t *blast = &fx.d[(fx.decal_next + fx.decal_cap - 1) % fx.decal_cap];
        CHECK(blast->live && blast->radius > 0.3f, "blast scorch larger than a bullet, r=%f", blast->radius);
    }

    /* pool never overflows: oldest particles are recycled */
    for (int i = 0; i < 500; i++)
        fx_explosion(&fx, origin, 1.0f);
    CHECK(fx_live(&fx) <= FX_MAX, "pool stays bounded");
    for (int i = 0; i < FX_MAX; i++)
        CHECK(isfinite(fx.p[i].pos[0]) && isfinite(fx.p[i].pos[2]), "finite positions");

    /* VIDEO MORE particles: a cap of 32 wraps the ring at 32 and kills what lay past it */
    CHECK(fx.cap == FX_MAX, "fx_init: the whole pool");
    fx_set_cap(&fx, 32);
    CHECK(fx.cap == 32 && fx.next < 32 && fx_live(&fx) <= 32, "cap 32: live %u next %u", fx_live(&fx), fx.next);
    for (int i = 0; i < 500; i++)
        fx_explosion(&fx, origin, 1.0f);
    CHECK(fx_live(&fx) == 32, "cap 32 full, got %u", fx_live(&fx));
    for (int i = 32; i < FX_MAX; i++)
        CHECK(!fx.p[i].live, "nothing past the cap (%d)", i);
    fx_set_cap(&fx, 0);
    CHECK(fx.cap == 1, "cap clamps to 1");
    fx_set_cap(&fx, 9999);
    CHECK(fx.cap == FX_MAX, "cap clamps to FX_MAX");

    /* fade and size stay in range over a particle's life */
    fx_particle_t p = fx.p[0];
    p.live = 1; p.age = 0; p.life = 1; p.size0 = 1; p.size1 = 3;
    CHECK(fabsf(fx_fade(&p) - 1.0f) < 1e-5f && fabsf(fx_size(&p) - 1.0f) < 1e-5f, "birth fade/size");
    p.age = 2;
    CHECK(fx_fade(&p) == 0.0f && fabsf(fx_size(&p) - 3.0f) < 1e-5f, "clamped past death");

    /* VIDEO presets: Performance 24/8s, Balanced 64/22s, Fidelity 128/45s. Extra stamps die. */
    fx_init(&fx);
    fx_set_decal_quality(&fx, 0);
    CHECK(fx.decal_cap == 24 && fx.decal_quality == 0, "Performance cap");
    for (int i = 0; i < 40; i++)
        fx_decal(&fx, origin, up, 0.03f);
    CHECK(fx_decal_live(&fx) == 24, "Performance full, got %u", fx_decal_live(&fx));
    float life0 = fx.d[0].life;
    CHECK(life0 > 7.0f && life0 < 9.0f, "Performance life ~8s, got %f", life0);
    fx_set_decal_quality(&fx, 2);
    CHECK(fx.decal_cap == 128 && fx_decal_live(&fx) == 24, "Fidelity keeps the 24 live");
    fx_decal(&fx, origin, up, 1.0f);
    CHECK(fx.d[(fx.decal_next + fx.decal_cap - 1) % fx.decal_cap].life > 40.0f, "Fidelity life ~45s");
    fx_set_decal_quality(&fx, 1);
    CHECK(fx.decal_cap == 64, "Balanced cap");
    fx_decal_t fade = { .live = 1, .life = 10, .decay = 2, .age = 0 };
    CHECK(fabsf(fx_decal_fade(&fade) - 1.0f) < 1e-5f, "full intensity before decay");
    fade.age = 9.0f;
    CHECK(fabsf(fx_decal_fade(&fade) - 0.5f) < 1e-5f, "OpenCE fade in the last decay_time");
    fade.age = 10.0f;
    CHECK(fx_decal_fade(&fade) == 0.0f, "dead at lifetime");
    fade.life = 0.0f; fade.age = 100.0f; fade.live = 1;
    CHECK(fx_decal_fade(&fade) == 1.0f, "OpenCE lifetime 0 stays");

    /* sprite rectangles are valid and inside the sheet */
    for (unsigned s = 0; s < FX_SHEETS; s++) {
        CHECK(fx_sheet_tag(s) != 0, "sheet %u has a tag", s);
        for (unsigned v = 0; v < FX_VARIANTS; v++) {
            float uv[4];
            fx_sprite_uv(s, v, uv);
            CHECK(uv[0] >= 0 && uv[1] >= 0 && uv[2] <= 1 && uv[3] <= 1 && uv[0] < uv[2] && uv[1] < uv[3], "uv %u/%u", s, v);
        }
    }

    puts(failures ? "FAILED" : "ok");
    return failures != 0;
}
