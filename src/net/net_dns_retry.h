/* Name lookup on a link that has just come up. Hardware 2026-11-10 (v41 broadband smoke): after the DCE directory's link was hung up and
 * reopened, the public list's getaddrinfo ran 1 ms after link-up and failed (XPLIST error=1 http=0 tls=9 ms_dns=0, tls holding getaddrinfo's
 * return): the resolver was not ready on the fresh link. A failed lookup is tried again, NET_DNS_TRIES in all with a short backoff (1.75 s at
 * most), before the fetch fails. Worker threads only: it sleeps. It stops waiting at once when go() says the caller was cancelled or is out of
 * time, and returns the last lookup's result. Header only, host tested (tests/net_dns_retry_test.c). */
#ifndef NET_DNS_RETRY_H
#define NET_DNS_RETRY_H
#include <netdb.h>
#include <stddef.h>

#define NET_DNS_TRIES 4u
#define NET_DNS_NAP_MS 50u

typedef int (*net_dns_lookup_fn)(const char *, const char *, const struct addrinfo *, struct addrinfo **);

/* tries (may be NULL): the lookups made. */
static inline int net_dns_lookup(net_dns_lookup_fn lookup, const char *host, const char *port, const struct addrinfo *hints,
                                 struct addrinfo **out, int (*go)(void *), void *context, void (*nap)(unsigned), unsigned *tries) {
    static const unsigned short backoff_ms[NET_DNS_TRIES - 1u] = { 250, 500, 1000 };
    for (unsigned i = 0;; i++) {
        *out = NULL;
        const int r = lookup(host, port, hints, out);
        if (tries) *tries = i + 1u;
        if (!r || i + 1u >= NET_DNS_TRIES) return r;
        for (unsigned waited = 0; waited < backoff_ms[i]; waited += NET_DNS_NAP_MS) {
            if (!go(context)) return r;
            nap(NET_DNS_NAP_MS);
        }
        if (!go(context)) return r;
    }
}
#endif
