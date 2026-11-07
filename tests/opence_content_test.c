#include "net/copyleft/opence_content.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); ++failures; } } while (0)
typedef struct { uint8_t *bytes; size_t size, maximum_read; int fail; } source_t;
static int read_at(void *ctx, uint32_t off, void *out, size_t n) {
    source_t *s = ctx;
    if (n > s->maximum_read) s->maximum_read = n;
    if (s->fail || off > s->size || n > s->size - off) return 0;
    memcpy(out, s->bytes + off, n); return 1;
}
static uint8_t *file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
    long n = ftell(f); if (n < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    uint8_t *p = malloc((size_t)n);
    if (!p || fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); fclose(f); return NULL; }
    fclose(f); *size = (size_t)n; return p;
}
static opence_session_t session(const uint8_t *native) {
    opence_session_t s; memset(&s, 0, sizeof(s));
    s.phase = OPENCE_LOBBY; s.revision = 1; s.admission_seed = 47; s.machine = 1;
    s.settings_valid = 1; s.settings_bytes = OPENCE_SESSION_SETTINGS_BYTES; s.player_count = 2;
    memcpy(s.settings.map_rules + 4, "levels\\test\\bloodgulch\\bloodgulch", 33);
    memcpy(s.settings.map_rules + 132, native, 104);
    memcpy(s.settings.ending + 8, native + 104, 44);
    s.settings.map_rules[238] = 2; s.settings.map_rules[242] = 2;
    s.settings.player_count = 2;
    s.settings.player_slots[0] = 3; s.settings.player_slots[1] = 7;
    s.settings.players[0][31] = 3; s.settings.players[1][31] = 7;
    s.settings.players[0][28] = 0; s.settings.players[1][28] = 1;
    return s;
}
int main(int argc, char **argv) {
    if (argc != 3 && argc != 4) return 2;
    size_t nn = 0, sn = 0; uint8_t *native = file(argv[1], &nn), *raw = file(argv[2], &sn);
    if (!native || nn != 148 || !raw || sn < 128) return 2;
    source_t source = {raw, sn, 0, 0};
    opence_content_t v; uint8_t scratch[128], hashes[96]; memcpy(hashes, raw + 32, 96);
    int opened = opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch);
    if (argc == 4 && !strcmp(argv[3], "--reject")) {
        CHECK(!opened); CHECK(!v.tags);
        free(native); free(raw); return failures ? 1 : 0;
    }
    CHECK(opened);
    if (argc == 4) {
        for (uint32_t i = 0; i < v.tags; ++i) {
            uint8_t row[12]; uint32_t index, id;
            CHECK(read_at(&source, 128u + i * 12u, row, sizeof(row)));
            id = row[0] | (uint32_t)row[1] << 8 | (uint32_t)row[2] << 16 | (uint32_t)row[3] << 24;
            CHECK(opence_content_tag(&v, read_at, &source, id, (const char *)row + 8, &index) && index == i);
            CHECK(!opence_content_tag(&v, read_at, &source, id ^ 0x10000u, (const char *)row + 8, &index));
        }
        for (uint32_t i = 0; i < v.damages; ++i) {
            uint32_t id; CHECK(opence_content_damage(&v, read_at, &source, i, &id));
        }
        for (uint32_t i = 0; i < v.projectiles; ++i) {
            uint32_t id, ids[4]; CHECK(opence_content_projectile(&v, read_at, &source, i, &id, ids));
        }
        CHECK(source.maximum_read <= 128);
        printf("private C reader: %u failures; tags=%u damage=%u projectiles=%u max_read=%zu\n",
               failures, v.tags, v.damages, v.projectiles, source.maximum_read);
        free(native); free(raw); return failures ? 1 : 0;
    }
    CHECK(v.tags == 3 && v.damages == 1 && v.projectiles == 1);
    uint32_t index, id, ids[4];
    CHECK(opence_content_tag(&v, read_at, &source, 0x55550000u, "bipd", &index) && index == 0);
    CHECK(!opence_content_tag(&v, read_at, &source, 0x44440000u, "bipd", &index));
    CHECK(!opence_content_tag(&v, read_at, &source, 0x55550000u, "weap", &index));
    CHECK(!opence_content_tag(&v, read_at, &source, UINT32_MAX, "bipd", &index));
    CHECK(opence_content_damage(&v, read_at, &source, 0, &id) && id == 0x55550001u);
    CHECK(!opence_content_damage(&v, read_at, &source, 1, &id));
    CHECK(opence_content_projectile(&v, read_at, &source, 0, &id, ids));
    CHECK(id == 0x55550002u && ids[0] == 0x55550001u && ids[1] == UINT32_MAX);
    CHECK(source.maximum_read <= 128);
    opence_session_t s = session(native), original = s;
    opence_profile_t p;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CONTENT_GAME_CAPABILITIES, &p) == OPENCE_CONTENT_MISSING_CAPABILITY);
    CHECK(p.required == OPENCE_CAP_ALL && p.missing == OPENCE_CAP_ALL);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);
    CHECK(memcmp(&s, &original, sizeof(s)) == 0);
    /* Every retained rule byte must be checked, including currently inert mode
     * defaults and reserved bytes. The independent pinned native oracle supplies
     * the reference bytes; this harness does not reconstruct those defaults. */
    for (unsigned i = 156; i < 236; ++i) {
        s.settings.map_rules[i] ^= 1;
        CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
        s.settings.map_rules[i] ^= 1;
    }
    for (unsigned i = 8; i < 52; ++i) {
        s.settings.ending[i] ^= 1;
        CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
        s.settings.ending[i] ^= 1;
    }
    /* Dedicated and player hosts as they really advertise; other flags and machines refused. */
    s.settings.map_rules[238] = 128;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);
    s.settings.map_rules[238] = 129;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[238] = 1;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[238] = 2;
    s.settings.map_rules[242] = 3;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[236] = 4;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);
    s.settings.map_rules[242] = 4;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[242] = 2;
    s.settings.map_rules[236] = 5;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[236] = 0;
    s.settings.map_rules[204] = 1;
    s.settings.ending[18] = s.settings.ending[19] = 1;
    s.settings.ending[32] = s.settings.ending[35] = 1;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &p) == 0);
    CHECK(!(p.required & OPENCE_CAP_VEHICLES) && !(p.required & OPENCE_CAP_MAP_WEAPONS));
    CHECK(p.required & OPENCE_CAP_EQUIPMENT_POWERUPS);
    CHECK(p.required & OPENCE_CAP_GRENADES);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, p.required & ~OPENCE_CAP_EQUIPMENT_POWERUPS, &p) == OPENCE_CONTENT_MISSING_CAPABILITY);
    CHECK(p.missing == OPENCE_CAP_EQUIPMENT_POWERUPS);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &p) == 0);
    /* Stock map rows: exact path, vehicles per map, Carousel's flamethrower, custom maps refused. */
    {
        opence_session_t m = s; opence_profile_t q; uint8_t keep[128]; memcpy(keep, s.settings.map_rules + 4, 128);
        const uint32_t game = OPENCE_CAP_ALL & ~OPENCE_CAP_VEHICLES;
#define SET_MAP(path) do { memset(m.settings.map_rules + 4, 0, 128); strcpy((char *)m.settings.map_rules + 4, path); } while (0)
        CHECK(opence_content_session_map(&s) && !strcmp(opence_content_session_map(&s)->folder, "bloodgulch"));
        CHECK(opence_content_stock_map(9) == opence_content_session_map(&s));
        CHECK(!opence_content_stock_map(OPENCE_STOCK_MAPS));
        for (unsigned i = 0; i < OPENCE_STOCK_MAPS; ++i) {
            const opence_stock_map_t *row = opence_content_stock_map(i);
            SET_MAP(row->scenario); CHECK(opence_content_session_map(&m) == row && row->mp_index == i);
            CHECK(opence_content_folder_map(row->folder) == row && opence_content_source_map(row->source_sha256) == row);
        }
        CHECK(!opence_content_folder_map("midship") && !opence_content_folder_map("a10") && !opence_content_folder_map(NULL));
        for (unsigned i = 0; i < 4; ++i) {
            static const char *const bad[4] = {"levels\\test\\deathisland\\deathisland", "custom_maps\\bloodgulch",
                "levels\\test\\bloodgulch", "levels\\test\\bloodgulch\\bloodgulch2"};
            SET_MAP(bad[i]); CHECK(!opence_content_session_map(&m));
            CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT, game, &q) == OPENCE_CONTENT_BAD_MAP);
        }
        SET_MAP("levels\\test\\bloodgulch\\bloodgulch"); m.settings.map_rules[120] = 1; /* junk after the name */
        CHECK(!opence_content_session_map(&m)); m.settings.map_rules[120] = 0;
        /* On foot, weapons on: rules bytes tested against the on-foot record just built. */
        m.settings.ending[8 + 27] = 0; /* no_map_weapons off */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT, game, &q) == OPENCE_CONTENT_BAD_RULES);
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_SLAYER, game, &q) == OPENCE_CONTENT_BAD_RULES);
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == 0);
        CHECK((q.required & OPENCE_CAP_MAP_WEAPONS) && !(q.required & OPENCE_CAP_VEHICLES) && !q.missing);
        m.settings.ending[8 + 24] = 0; /* loadout category is also the host's own */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == 0);
        m.settings.ending[8 + 24] = 2; CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == OPENCE_CONTENT_BAD_RULES);
        m.settings.ending[8 + 24] = 1; m.settings.map_rules[204] = 2; /* a vehicle set is not on foot */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == OPENCE_CONTENT_BAD_RULES); m.settings.map_rules[204] = 1;
        SET_MAP("levels\\test\\carousel\\carousel");
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == OPENCE_CONTENT_MISSING_CAPABILITY);
        CHECK(q.missing == OPENCE_CAP_MAP_WEAPONS);
        m.settings.ending[8 + 27] = 1; /* the same map with no map weapons has nothing missing */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT, game, &q) == 0);
#undef SET_MAP
        CHECK(!memcmp(keep, s.settings.map_rules + 4, 128));
    }
    opence_load_ticket_t t, before;
    CHECK(opence_content_profile(&s,OPENCE_PROFILE_ON_FOOT,0,&p)==OPENCE_CONTENT_MISSING_CAPABILITY);
    opence_profile_t missing=p;
    CHECK(!opence_content_ticket(&t,&s,91,&p,&v,read_at,&source));
    CHECK(opence_content_world_ticket(&t,&s,91,&p,&v,read_at,&source));
    CHECK(opence_content_ticket_current(&t,&s,91) && !memcmp(&p,&missing,sizeof p));
    CHECK(!s.precached && !s.loaded_revision && p.missing!=0);
    p.revision++; CHECK(!opence_content_world_ticket(&t,&s,91,&p,&v,read_at,&source));p=missing;
    CHECK(opence_content_profile(&s,OPENCE_PROFILE_ON_FOOT,OPENCE_CAP_ALL,&p)==0);
    CHECK(opence_content_ticket(&t, &s, 91, &p, &v, read_at, &source)); before = t;
    CHECK(sizeof(t) == 64 && !memcmp(t.source_sha256, hashes, 32));
    CHECK(t.slots[0] == 3 && t.slots[1] == 7 && t.local_slot == 7);
    CHECK(opence_content_ticket_current(&t, &s, 91));
    CHECK(!opence_content_ticket_current(&t, &s, 92));
    s.revision++; CHECK(!opence_content_ticket_current(&t, &s, 91)); s.revision--;
    s.admission_seed++; CHECK(!opence_content_ticket_current(&t, &s, 91)); s.admission_seed--;
    s.settings.players[0][0]++; CHECK(!opence_content_ticket_current(&t, &s, 91)); s.settings.players[0][0]--;
    s.settings.players[1][29] = 1;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_ROSTER);
    CHECK(!opence_content_ticket_current(&t, &s, 91)); s.settings.players[1][29] = 0;
    s.phase = OPENCE_LOADING; CHECK(opence_content_ticket_current(&t, &s, 91));
    s.phase = OPENCE_LOADED; CHECK(opence_content_ticket_current(&t, &s, 91));
    s.phase = OPENCE_CLOSED; CHECK(!opence_content_ticket_current(&t, &s, 91));
    CHECK(!memcmp(&before, &t, sizeof(t)));
    CHECK(!s.precached && !s.content_revision && !s.loaded_revision && !s.start_requested);
    hashes[0] ^= 1; CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch)); hashes[0] ^= 1;
    CHECK(!v.tags);
    raw[sn - 1] ^= 1; CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch)); raw[sn - 1] ^= 1;
    CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn - 1, hashes, scratch));
    source.fail = 1; CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch));
    printf("opence_content: %u failures; ticket=%zu profile=%zu view=%zu scratch=128\n", failures, sizeof(t), sizeof(p), sizeof(v));
    free(native); free(raw); return failures ? 1 : 0;
}
