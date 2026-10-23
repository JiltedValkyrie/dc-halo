#include "menu_cache.h"
#include <string.h>

static void copy_text(char *to, size_t size, const char *from) {
    if (!from) from = "";
    strncpy(to, from, size - 1);
    to[size - 1] = 0;
}

static int same_text(const char *held, size_t size, const char *now) {
    char buffer[96];
    copy_text(buffer, size < sizeof(buffer) ? size : sizeof(buffer), now);
    return !strcmp(held, buffer);
}

int menu_cache_changed(menu_cache_t *cache, const menu_t *menu, const menu_draw_info_t *info) {
    const unsigned key = menu_draw_time_key(menu, info->now);
    if (cache->valid && !memcmp(&cache->menu, menu, sizeof(*menu)) && cache->controller == info->controller && cache->resident == info->resident &&
        cache->level_paused == info->level_paused && cache->saved_ok == info->saved_ok && cache->music_ready == info->music_ready && cache->music_muted == info->music_muted &&
        cache->time_key == key && same_text(cache->version, sizeof(cache->version), info->version) &&
        same_text(cache->save_message, sizeof(cache->save_message), info->save_message) && same_text(cache->campaign_error, sizeof(cache->campaign_error), info->campaign_error))
        return 0;
    memcpy(&cache->menu, menu, sizeof(*menu));
    cache->controller = info->controller; cache->resident = info->resident; cache->level_paused = info->level_paused;
    cache->saved_ok = info->saved_ok; cache->music_ready = info->music_ready; cache->music_muted = info->music_muted;
    cache->time_key = key;
    copy_text(cache->version, sizeof(cache->version), info->version);
    copy_text(cache->save_message, sizeof(cache->save_message), info->save_message);
    copy_text(cache->campaign_error, sizeof(cache->campaign_error), info->campaign_error);
    cache->valid = 1;
    return 1;
}

void menu_cache_invalidate(menu_cache_t *cache) { cache->valid = 0; }
