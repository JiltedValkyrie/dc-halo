#ifndef LOADING_H
#define LOADING_H
#include <stdio.h>
/* Call between scenes, with PVR initialized, before blocking asset I/O. */
void loading_show(const char *stage, const char *asset);
/* Keep streaming audio fed while a shot boundary loads assets. */
void loading_set_tick(void (*tick)(void));
/* Reads one asset/range, reporting actual bytes. Never call inside a scene. */
int loading_read(FILE *file, long offset, void *data, size_t bytes);
#endif
