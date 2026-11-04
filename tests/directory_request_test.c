#include "net/directory_request.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    directory_request_t r = {0};
    directory_row_t row = {{127,0,0,1}, 2302, 1, 2, "fixture", "bloodgulch"};
    unsigned char body[DIRECTORY_RESPONSE_MAX] = {1};
    assert(r.status == DIRECTORY_UNAVAILABLE);
    assert(!directory_request_begin(&r, 0, 0));
    uint32_t g = directory_request_begin(&r, 0, 1);
    assert(g && directory_request_append(&r, g, body, sizeof body));
    assert(!directory_request_append(&r, g, body, 1));
    assert(r.status == DIRECTORY_FAILED && !r.length && !r.count);
    assert(!directory_request_finish(&r, g, 1, &row, 1));
    g = directory_request_begin(&r, 1, 1);
    assert(directory_request_append(&r, g, body, 4));
    assert(!directory_request_finish(&r, g, 0, &row, 1));
    assert(r.status == DIRECTORY_FAILED && !r.response[0]);
    g = directory_request_begin(&r, 2, 1);
    assert(directory_request_append(&r, g, body, 4));
    uint32_t newer = directory_request_begin(&r, 3, 1);
    assert(!directory_request_append(&r, g, body, 4));
    assert(!directory_request_finish(&r, g, 1, &row, 1));
    assert(directory_request_append(&r, newer, body, 4));
    assert(directory_request_finish(&r, newer, 1, &row, 1));
    assert(r.status == DIRECTORY_READY && r.count == 1 && !r.length);
    assert(!memcmp(&r.rows[0], &row, sizeof row));
    directory_request_cancel(&r);
    assert(r.status == DIRECTORY_CANCELLED && !r.count);
    assert(!directory_request_finish(&r, newer, 1, &row, 1));
    g = directory_request_begin(&r, UINT32_MAX - 100, 1);
    directory_request_tick(&r, 50);
    assert(r.status == DIRECTORY_PENDING);
    directory_request_tick(&r, DIRECTORY_TIMEOUT_MS);
    assert(r.status == DIRECTORY_FAILED);
    g = directory_request_begin(&r, 0, 1);
    assert(!directory_request_append(&r, g, NULL, 1));
    g = directory_request_begin(&r, 0, 1);
    assert(directory_request_append(&r, g, body, 1));
    assert(!directory_request_finish(&r, g, 1, &row, DIRECTORY_ROWS_MAX + 1));
    g = directory_request_begin(&r, 0, 1);
    assert(directory_request_append(&r, g, body, 1));
    memset(row.name, 'a', sizeof row.name);
    assert(!directory_request_finish(&r, g, 1, &row, 1));
    r.generation = UINT32_MAX;
    assert(!directory_request_begin(&r, 0, 1));
    assert(r.status == DIRECTORY_UNAVAILABLE);
    printf("directory lifecycle passed; caller storage=%zu bytes\n", sizeof r);
    return 0;
}
