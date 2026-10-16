#ifndef LOADING_H
#define LOADING_H
#include <stdio.h>
/* Call between scenes, with PVR initialized, before blocking asset I/O. */
void loading_show(const char *stage, const char *asset);
/* A line under the status on every loading screen until cleared (NULL): the Alpha map warning (docs/MAPS.md). */
void loading_set_banner(const char *text);
/* Keep streaming audio fed while a shot boundary loads assets. */
void loading_set_tick(void (*tick)(void));
/* Reads one asset/range, reporting actual bytes. Never call inside a scene. */
int loading_read(FILE *file, long offset, void *data, size_t bytes);
#endif
