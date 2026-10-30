/* Host test (dc-halo-vehicles, 2026-10-30): src/dmgtarget.c, d40's invisible damage detectors as damage targets.
 *   dmgtarget_test [<d40 campaign/targets.bin>]
 * Writes a synthetic targets.bin (two spheres), then proves the ray, the area distance, the damage to depletion, the health the script reads, can/cannot take damage,
 * and a malformed file; with the real d40 file, eight 125 vitality spheres of radius 0.6. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/dmgtarget.c"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failed = 1; } } while (0)

static void write_file(const char *path, uint32_t count, const float rows[][7], uint32_t flags1) {
    FILE *f = fopen(path, "wb");
    fwrite("DCDT", 1, 4, f);
    uint32_t v = 1; fwrite(&v, 4, 1, f); fwrite(&count, 4, 1, f);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t name = (uint32_t)rows[i][0], flags = i == 1 ? flags1 : 0, spare = 0;
        fwrite(&name, 4, 1, f); fwrite(&rows[i][1], 4, 3, f); fwrite(&rows[i][4], 4, 1, f); fwrite(&rows[i][5], 4, 1, f); fwrite(&flags, 4, 1, f); fwrite(&spare, 4, 1, f);
    }
    fclose(f);
}

int main(int argc, char **argv) {
    const float rows[2][7] = { { 20, 10, 0, 5, 0.6f, 125.0f, 0 }, { 21, 20, 0, 5, 0.6f, 125.0f, 0 } };
    const char *path = "dmgtarget_test.bin";
    write_file(path, 2, rows, 0);
    CHECK(dmgt_load(path) == 0 && dmgt_count() == 2, "load");
    CHECK(dmgt_has(20) && dmgt_has(21) && !dmgt_has(22), "names");
    const float from[3] = { 0, 0, 5 }, dir[3] = { 1, 0, 0 };
    float d, n[3];
    CHECK(dmgt_ray(from, dir, 100.0f, 0.0f, &d, n) == 0 && d > 9.39f && d < 9.41f && n[0] < -0.99f, "ray hits the near sphere at 9.4 (%.3f)", (double)d);
    CHECK(dmgt_ray(from, dir, 9.0f, 0.0f, &d, n) == -1, "short ray");
    const float high[3] = { 0, 0, 7 };
    CHECK(dmgt_ray(high, dir, 100.0f, 0.0f, &d, n) == -1, "a ray over the spheres misses");
    CHECK(dmgt_ray(high, dir, 100.0f, 1.5f, &d, n) == 0, "grown by the projectile radius it hits");
    CHECK(dmgt_distance(0, from) > 9.3f && dmgt_distance(0, rows[0] + 1) == 0.0f, "area distance: 0 inside");
    CHECK(dmgt_max_body(0) == 125.0f && dmgt_health_milli(20) == 1000, "whole");
    CHECK(dmgt_damage(0, 0.5f) == 0 && dmgt_health_milli(20) == 500, "half");
    CHECK(dmgt_damage(0, 0.45f) == 0 && dmgt_health_milli(20) <= 50, "the script's <= 0.1 reads at %d", dmgt_health_milli(20));
    CHECK(dmgt_damage(0, 0.5f) == 1 && dmgt_health_milli(20) == 0, "depleted");
    CHECK(dmgt_ray(from, dir, 100.0f, 0.0f, &d, n) == 1, "the depleted one is gone: the ray reaches the next");
    CHECK(dmgt_distance(0, from) < 0.0f && dmgt_damage(0, 1.0f) == 0, "no more damage to a depleted one");
    dmgt_set_damageable(21, 0);   /* object_cannot_take_damage */
    CHECK(dmgt_damage(1, 0.5f) == 0 && dmgt_health_milli(21) == 1000, "cannot take damage: unchanged");
    dmgt_set_damageable(21, 1);
    CHECK(dmgt_damage(1, 0.5f) == 0 && dmgt_health_milli(21) == 500, "can take damage again");
    CHECK(dmgt_health_milli(99) == -1, "no such target: -1");
    CHECK(dmgt_load(path) == 0 && dmgt_health_milli(20) == 1000, "a reload starts whole");
    write_file(path, 2, rows, 1);   /* the second starts unable to take damage */
    CHECK(dmgt_load(path) == 0 && dmgt_damage(1, 1.0f) == 0, "flag bit 0");
    FILE *f = fopen(path, "wb"); fwrite("DCDX", 1, 4, f); fclose(f);
    CHECK(dmgt_load(path) == -1 && dmgt_count() == 0, "bad magic");
    CHECK(dmgt_load("no such file") == -1, "missing file");
    remove(path);
    if (argc > 1) {
        CHECK(dmgt_load(argv[1]) == 0 && dmgt_count() == 8, "real d40 file: %d targets", dmgt_count());
        for (int i = 0; i < dmgt_count(); i++) CHECK(dmgt_max_body(i) == 125.0f, "target %d vitality", i);
    }
    printf("dmgtarget: %s\n", failed ? "FAILED" : "passed");
    return failed;
}
