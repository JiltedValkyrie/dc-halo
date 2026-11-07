# Gateway checkpoint

2026-11-04 phase5: source-ready candidate;23 gateway fixtures and8 proxy tests PASS.
Lead owns commit/integration. Final scoped security/parity review PASS. No worker
commit, public configuration, public deployment or emulator pair performed.

Owned files: this directory plus advertisedEndpoint preservation in adjacent
bridge-proxy.mjs and tests/bridge-proxy.test.mjs. Lead's other changes preserved.

Native backend libslirp4.9.1 pinned9c744e1e52aa0d9646ed91d789d588696292c21e;
private source/dependencies/build outside repository. -Wall -Wextra -Werror PASS.
No global package installation or network configuration. Existing adapter port18096
and original helper preserved for Lead's probe; expanded helper built separately.

Implemented:
- Raw Ethernet WSS14..1514bytes; native BE16+frame IPC; per-lease isolated stack.
- Authenticated loopback HTTP/WS,2leases,600s, teardown/reply/queue bounds.
- Exact fixed directory A/IN virtual DNS and bounded initial TLS ClientHello SNI.
- Master-signed catalogue admission using installed cryptography41.0.7, Go signed
  vector,32 live IPv4+UDP tuples,90s TTL, signature/time/schema checks, TLS fetch.
- Killable5s fetch subprocess; parent-only bounded snapshot pipe; generation,
  expiry and ingress/egress revocation; full socket cleanup on lease/session end.
- Explicit RFC1918 CIDRs for controlled LAN only; default reserved/private denial.
- Fixed HOST mapping requires all4 operator bind/advertised IP/port pins. Default
  loopback mapping stays unadvertisable. Client DCEDIR02 advertised_port uses
  configured external port; actual guest game socket remains5150.
- Proxy preserves strictly validated advertisedEndpoint only for DCE host shape.

Tests include DHCP/ARP, native TCP+UDP payload/replies, isolated-stack and fixed
private-interface HOST roundtrips, auth/ownership/expiry, actual ARP over WS,
DNS/TLS refusals, split ClientHello hold/release, Go signature fixture, signed
catalogue->parent->control pipe->UDP, invalid-signature revocation, late-reply
filter, TTL, control replay/oversize/EOF and actual fetch cancellation/reaping.

Final candidate Linux proc snapshots (not gameplay peaks): helper afterARP
RSS3072KiB/VSZ5804KiB; idle adapterRSS26112KiB/VSZ34588KiB; temporary catalogue
fetch duringTLS RSS27264KiB/VSZ34212KiB.1thread each. Game RAM/VRAM/AICA delta0.

Remaining: Lead runtime configuration and real guest TLS/list/
join test, directory production origin/key/CA selection, authorized host mapping,
registry challenge proof and user-operated two-device gameplay. No WAN/gameplay
acceptance inferred from fixtures. Current DCE directory service commit reference:
e9b36f53 in the directory server, then at tools/dce-directory-server and since moved to its own repository; public service not deployed.
