/* Read-only access to the a10 asset paks on the disc (/cd/a10/...). Formats: docs/archive/reference/ASSETS.md. */
#ifndef HALO_ASSETS_H
#define HALO_ASSETS_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t tag_index;
    char cls[4];       /* tag class, stored big-endian as in the cache ("scnr", "bitm", ...) */
    uint32_t offset;   /* from the start of the pak */
    uint32_t size;
} asset_entry;

typedef struct {
    void *file;        /* FILE * */
    char magic[4];
    uint32_t count;
    asset_entry *entries;
} asset_pak;

/* DCTG (tags.pak) and DCMP (models.pak) use the same 4+4 header; entries are {tag, offset, size} / {tag, cls, offset, size}. */
int asset_pak_open(asset_pak *pak, const char *path);
void asset_pak_close(asset_pak *pak);
const asset_entry *asset_pak_find(const asset_pak *pak, uint32_t tag_index);
/* Allocates 32-byte aligned memory; free with free(). Returns NULL on error. */
void *asset_pak_load(const asset_pak *pak, const asset_entry *entry);

/* tagindex.bin */
void asset_tagindex_close(void);   /* a map change: the next open reads the new map's index */
int asset_tagindex_open(const char *path);
void asset_set_read_tick(void (*tick)(void));   /* called after each 64 KB chunk of the tagindex read (loading_set_tick sets it) */
const char *asset_tag_name(uint32_t tag_index);
const char *asset_tag_class(uint32_t tag_index);   /* 4 chars, not NUL terminated; NULL if out of range */
uint32_t asset_tag_count(void);
/* Keeps only the names keep() wants (the others: asset_tag_name NULL), gives the rest of the table back; the bytes freed. asset_tagindex_open reads it all again. */
size_t asset_tag_names_drop(int (*keep)(const char *name));
int asset_tag_names_dropped(void);

#endif
