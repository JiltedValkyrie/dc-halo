#include "net/directory_request.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    directory_request_t r = {0};
    unsigned char body[DIRECTORY_RESPONSE_MAX] = {1};
    assert(r.status == DIRECTORY_UNAVAILABLE);
    assert(!directory_request_begin(&r, 0, 0));
    uint32_t g = directory_request_begin(&r, 0, 1);
    assert(g && directory_request_append(&r, g, body, sizeof body));
    assert(!directory_request_append(&r, g, body, 1));
    assert(r.status == DIRECTORY_FAILED && !r.length && !r.result.count);
    assert(!directory_request_finish(&r, g, NULL, NULL, NULL));
    g = directory_request_begin(&r, 1, 1);
    assert(directory_request_append(&r, g, body, 4));
    assert(!directory_request_finish(&r, g, NULL, NULL, NULL));
    assert(r.status == DIRECTORY_FAILED && !r.response[0]);
    g = directory_request_begin(&r, 2, 1);
    assert(directory_request_append(&r, g, body, 4));
    uint32_t newer = directory_request_begin(&r, 3, 1);
    assert(!directory_request_append(&r, g, body, 4));
    assert(!directory_request_finish(&r, g, NULL, NULL, NULL));
    assert(directory_request_append(&r, newer, body, 4));
    /* Complete authenticated success path lives in test_directory_response. */
    directory_request_cancel(&r);
    assert(r.status == DIRECTORY_CANCELLED && !r.result.count);
    assert(!directory_request_finish(&r, newer, NULL, NULL, NULL));
    g = directory_request_begin(&r, UINT32_MAX - 100, 1);
    directory_request_tick(&r, 50);
    assert(r.status == DIRECTORY_PENDING);
    directory_request_tick(&r, DIRECTORY_TIMEOUT_MS);
    assert(r.status == DIRECTORY_FAILED);
    g = directory_request_begin(&r, 0, 1);
    assert(!directory_request_append(&r, g, NULL, 1));
    r.generation = UINT32_MAX;
    assert(!directory_request_begin(&r, 0, 1));
    assert(r.status == DIRECTORY_UNAVAILABLE);
    printf("directory lifecycle passed; caller storage=%zu bytes\n", sizeof r);
    return 0;
}
