/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_content_kos.h"
#include <limits.h>

int opence_content_file_read(void *ctx, uint32_t offset, void *out, size_t size) {
    FILE *f=(FILE *)ctx;
    if (!f || !out || offset>INT32_MAX || size>INT32_MAX-offset) return 0;
    return fseek(f,(long)offset,SEEK_SET)==0 && disc_fread(out,1,size,f)==size && !ferror(f);
}
static int map_path(char path[256], const char *root, const char *map, const char *file) {
    char rel[160];
    int n=snprintf(rel,sizeof rel,"%s/%s",map,file);
    return n>0 && n<(int)sizeof rel && net_manifest_join_path(path,root,rel);
}
typedef struct {
    FILE *file;
    net_manifest_continue_fn keep;
    void *user;
    int cancelled;
} content_reader_t;
static int cancellable_read(void *ctx, uint32_t offset, void *out, size_t size) {
    content_reader_t *r=ctx;
    if (r->keep && !r->keep(r->user)) { r->cancelled=1; return 0; }
    return opence_content_file_read(r->file,offset,out,size);
}
/* The files themselves are checked once, when the image is made (tools/net/net_version.py in
 * make mp-disc): every manifest row, and the SHA-256 of tagindex.bin and weapons.bin against OCCT.
 * Here: the two small sidecars and the manifest's header, for what the session reads from them.
 * A missing or bad one is a refusal. */
int opence_content_verify(const char *root, const char *map, opence_verified_content_t *out,
                           net_manifest_continue_fn keep, void *user) {
    if (!out) return NET_DATA_FORMAT;
    memset(out,0,sizeof *out);
    /* Stock maps only: the folder comes from our table, no peer path enters I/O. */
    if (!root || !map || !opence_content_folder_map(map)) return NET_DATA_FORMAT;
    if (keep && !keep(user)) return NET_DATA_CANCEL;
    char path[256]; uint8_t hashes[96], scratch[128]; net_manifest_t manifest;
    if (!map_path(path,root,map,"pvp_manifest.bin")) return NET_DATA_FORMAT;
    FILE *f=disc_fopen(path,"rb"); if (!f) return NET_DATA_IO;
    int valid=disc_fread(scratch,1,16,f)==16 && !ferror(f) && net_manifest_begin(&manifest,scratch,16);
    if (fclose(f)) return NET_DATA_IO;
    if (!valid) return NET_DATA_FORMAT;
    if (!map_path(path,root,map,"opence_source.bin")) return NET_DATA_FORMAT;
    f=disc_fopen(path,"rb"); if (!f) return NET_DATA_IO;
    valid=disc_fread(scratch,1,48,f)==48 && !disc_fread(scratch+48,1,1,f) && !ferror(f);
    if (fclose(f)) return NET_DATA_IO;
    if (!valid || memcmp(scratch,"OCID",4) || net_get16(scratch+4)!=1 ||
        net_get16(scratch+6)!=48 || (!net_get32(scratch+8) && !net_get32(scratch+12))) return NET_DATA_FORMAT;
    memcpy(hashes,scratch+16,32);
    if (!map_path(path,root,map,"opence_content.bin")) return NET_DATA_FORMAT;
    f=disc_fopen(path,"rb"); if (!f) return NET_DATA_IO;
    /* OCCT's own tagindex and weapons hashes: the image step compared them with the files. */
    long end=-1;
    valid=fseek(f,0,SEEK_END)==0 && (end=ftell(f))>=128 && fseek(f,64,SEEK_SET)==0 &&
          disc_fread(hashes+32,1,64,f)==64 && !ferror(f);
    int result=valid?NET_DATA_OK:NET_DATA_FORMAT;
    content_reader_t reader={f,keep,user,0}; opence_content_t view;
    if (!result) {
        valid=opence_content_open(&view,cancellable_read,&reader,(uint32_t)end,hashes,scratch);
        result=reader.cancelled?NET_DATA_CANCEL:(valid?NET_DATA_OK:NET_DATA_MISMATCH);
    }
    if (fclose(f) && !result) result=NET_DATA_IO;
    if (!result && keep && !keep(user)) result=NET_DATA_CANCEL;
    if (!result) { out->view=view; out->manifest_crc=manifest.expected_crc; memcpy(out->source_sha256,hashes,32); }
    return result;
}
