/* net_dns_retry.h with a mocked getaddrinfo: a lookup that fails right after link-up is tried again with a backoff, bounded, and a cancel
 * stops the wait at once. Run by tests/test_crossplay_public.py DnsRetry. */
#include "net/net_dns_retry.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static unsigned fail_left, calls, napped, go_left;
static struct addrinfo found;
static int lookup(const char *host, const char *port, const struct addrinfo *hints, struct addrinfo **out) {
    (void)host; (void)port; (void)hints;
    calls++;
    if (fail_left) { fail_left--; return EAI_AGAIN; }
    *out = &found;
    return 0;
}
static int go(void *context) { (void)context; if (!go_left) return 0; go_left--; return 1; }
static void nap(unsigned ms) { napped += ms; }
static int resolve(unsigned fails, unsigned allowed, unsigned *tries, struct addrinfo **out) {
    fail_left = fails; calls = 0; napped = 0; go_left = allowed;
    const struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    return net_dns_lookup(lookup, "stats.example", "443", &hints, out, go, NULL, nap, tries);
}

int main(void) {
    struct addrinfo *out; unsigned tries;
    /* resolves at once: one lookup, no wait */
    CHECK(resolve(0, 1000, &tries, &out) == 0 && out == &found && tries == 1 && calls == 1 && !napped);
    /* the fresh link: two failures, then the name resolves (250 + 500 ms of backoff) */
    CHECK(resolve(2, 1000, &tries, &out) == 0 && out == &found && tries == 3 && calls == 3 && napped == 750);
    /* never resolves: NET_DNS_TRIES lookups, 1.75 s of backoff at most, the last error returned */
    CHECK(resolve(100, 1000, &tries, &out) == EAI_AGAIN && !out && tries == NET_DNS_TRIES && calls == NET_DNS_TRIES && napped == 1750);
    /* cancelled (or out of time) during the first wait: no further lookup, the wait ends at once */
    CHECK(resolve(2, 0, &tries, &out) == EAI_AGAIN && tries == 1 && calls == 1 && !napped);
    CHECK(resolve(2, 3, &tries, &out) == EAI_AGAIN && tries == 1 && calls == 1 && napped == 3 * NET_DNS_NAP_MS);
    /* tries may be NULL */
    CHECK(resolve(1, 1000, NULL, &out) == 0 && calls == 2);
    printf("net_dns_retry: %d failures\n", failures);
    return failures != 0;
}
