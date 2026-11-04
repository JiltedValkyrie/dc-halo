#ifndef DCE_DIRECTORY_DCE_H
#define DCE_DIRECTORY_DCE_H
#include "directory_response.h"
typedef struct {
    char id[17], key_id[17], instance[17], name[33];
    uint32_t build,map_crc,ip,updated,expires,sequence,time;
    uint16_t port;
    uint8_t map,mode,score,players,capacity;
} directory_dce_entry_t;
typedef struct {
    directory_dce_entry_t entries[DIRECTORY_ROWS_MAX];
    uint32_t master_time;
    unsigned count;
    uint8_t truncated;
} directory_dce_response_t;
typedef struct {
    char id[17];
    uint8_t ticket[16];
    uint32_t master_time,expires;
} directory_dce_ticket_t;
int directory_dce_read(directory_dce_response_t *,const uint8_t *,size_t,
    const directory_headers_t *,const directory_trust_t *,const directory_crypto_t *,const char *signature_time);
int directory_dce_ticket_read(directory_dce_ticket_t *,const uint8_t *,size_t,
    const directory_headers_t *,const directory_trust_t *,const directory_crypto_t *,const char *signature_time);
#endif
