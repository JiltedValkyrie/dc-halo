/* Shared bounded JSON primitives. No allocation; borrowed spans. Validate the
 * complete document only AFTER authenticating its exact bytes. */
#ifndef DCE_DIRECTORY_JSON_H
#define DCE_DIRECTORY_JSON_H
#include <stddef.h>
#include <stdint.h>
typedef struct {const uint8_t *p,*end;} directory_json_cursor_t;
typedef struct {const uint8_t *p;size_t n;} directory_json_span_t;
typedef struct {directory_json_cursor_t j;unsigned first;uint8_t close;} directory_json_iter_t;
int directory_json_valid(const uint8_t *,size_t);
int directory_json_begin(directory_json_iter_t *,directory_json_span_t,unsigned char opening);
int directory_json_next(directory_json_iter_t *,char key[32],directory_json_span_t *);
int directory_json_text(directory_json_span_t,char *,size_t);
int directory_json_uint(directory_json_span_t,uint32_t *);
int directory_json_lower_hex(const char *,size_t);
int directory_json_master(directory_json_span_t,const char key_id[17],uint32_t now,uint32_t *time);
#endif
