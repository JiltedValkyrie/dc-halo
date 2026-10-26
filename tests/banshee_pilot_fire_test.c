/* Host harness for src/pilot_fire.h, the Banshee pilot's fire-state machine (level.c vehicle_pilot_fire feeds it). tests/test_banshee_pilot_fire.py builds and runs it.
 * Scenarios tick the machine 30 Hz with a fixed random stream (Normal rows: 1.0) and count shots, bursts, pauses and rods. */
#include <stdio.h>
#include <string.h>
#include "pilot_fire.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint32_t rng_state = 12345u;
static float rnd(void *u) { (void)u; rng_state = rng_state * 1664525u + 1013904223u; return (float)(rng_state >> 8) / 16777216.0f; }
static int allow_value = 1;
static int allow(void *u) { (void)u; return allow_value; }
static const pf_ops_t ops = { rnd, allow, NULL };

static wpn_ai_fire_t banshee(void) {
    wpn_ai_fire_t p;
    memset(&p, 0, sizeof(p));
    p.rate_of_fire = 4.0f; p.weapon_damage_modifier = 0.5f; p.special_fire_mode = WPN_SPECIAL_SECONDARY_TRIGGER;
    p.burst_duration_lo = 1.0f; p.burst_duration_hi = 1.25f; p.burst_separation_lo = 0.6f; p.burst_separation_hi = 0.8f;
    p.new_target_pattern_time = 1.0f;
    p.new_target = (wpn_ai_pattern_t){ 0.75f, 1.5f, 1.0f, 2.0f };
    p.moving = (wpn_ai_pattern_t){ 0.75f, 1.0f, 0.0f, 2.0f };
    return p;
}

static pf_in_t input(const wpn_ai_fire_t *p) {
    pf_in_t in;
    memset(&in, 0, sizeof(in));
    in.p = p; in.exists = 1; in.target = 5; in.in_range = 1; in.aligned = 1;
    in.rate_of_fire_row = in.burst_separation_row = in.new_target_delay_row = 1.0f;
    return in;
}

int main(void) {
    const wpn_ai_fire_t p = banshee();
    pilot_fire_t s;
    pf_in_t in = input(&p);
    int t;

    /* 1. 60 s of a target in range and aligned, rods allowed, a strafing charge every 5 s: bursts back to back, spaced lastfire + 1 + S */
    pilot_fire_reset(&s);
    int bolts = 0, bursts = 0, firing = 0, last_fire = -1, burst_start = -1, prev_rod = 0, rod_bursts = 0, first_rod = -1, spacing_bad = 0, gap_min = 1000, last_bolt = -100, pause_len = 0;
    int cycle_min = 1000, cycle_max = 0, rod_gap_min = 100000, last_rod_start = -1;
    for (t = 0; t < 1800; t++) {
        in.strafe = t % 150 != 0;
        const int held = pilot_fire_step(&s, &in, &ops);
        if (s.started) {
            if (burst_start >= 0) {
                if (t != last_fire + 1 + pause_len) spacing_bad++;
                if (t - burst_start < cycle_min) cycle_min = t - burst_start;
                if (t - burst_start > cycle_max) cycle_max = t - burst_start;
            }
            burst_start = t; bursts++; firing = 1;
            CHECK(s.damage_mod == 0.5f, "tick %d: burst damage modifier %.2f", t, s.damage_mod);
            if (bursts == 1) CHECK(s.clock == 1 && s.pat == 1, "the first burst: new target clock %d (OpenCE increments, then resets on the change: 1) pattern %d", s.clock, s.pat);
        }
        if (s.state == PF_PAUSING && firing) { pause_len = s.timer; firing = 0; }
        CHECK(!((held & 1) && (held & 2)), "tick %d: both triggers", t);
        CHECK(!held || s.state == PF_BURSTING, "tick %d: a trigger held outside a burst", t);
        if (held & 1) { bolts++; if (t - last_bolt < gap_min) gap_min = t - last_bolt; last_bolt = t; }
        if (s.state == PF_BURSTING) last_fire = t;
        if ((held & 2) && !prev_rod) { rod_bursts++; if (first_rod < 0) first_rod = t; if (last_rod_start >= 0 && t - last_rod_start < rod_gap_min) rod_gap_min = t - last_rod_start; last_rod_start = t; }
        prev_rod = (held & 2) != 0;
    }
    printf("60 s: %d bursts, start-to-start %d..%d ticks, %d bolt pulls (shortest gap %d), %d rod bursts, first rod tick %d, spacing errors %d\n",
           bursts, cycle_min, cycle_max, bolts, gap_min, rod_bursts, first_rod, spacing_bad);
    CHECK(spacing_bad == 0, "the next burst starts S ticks after the pause began = lastfire + 1 + S (%d off)", spacing_bad);
    CHECK(gap_min >= 5, "pulses at least 5 ticks apart (%d)", gap_min);
    CHECK(rod_bursts >= 3 && rod_bursts <= 5, "rod bursts in 60 s: %d (the first at the target's first tick, then the delay of 10-11.5 s and 3 strafing charges apart)", rod_bursts);
    CHECK(first_rod == 1, "the special fire delay starts at 0: the first rod burst is the first burst (%d)", first_rod);
    CHECK(rod_gap_min >= 300, "rod bursts at least the special fire delay (10 s) apart: %d ticks", rod_gap_min);

    /* 2. normal bursts (old target, still ship): D in 30..37 fires D ticks, then the pause S in 18..24 begins the tick after the last shot; 8 tick pulses: 4 or 5 a burst */
    pilot_fire_reset(&s); in = input(&p); in.strafe = 0; allow_value = 0;
    for (t = 0; t < 70; t++) pilot_fire_step(&s, &in, &ops);   /* the new target burst and its pause run; the clock passes 30 */
    int seen = 0, pulse_min = 9, pulse_max = 0, cycle_lo = 1000, cycle_hi = 0;
    for (int n = 0; n < 60 && seen < 12; n++) {
        int pulses = 0, d, S = 0, pat, fired = 0;
        for (t = 0; t < 200 && !s.started; t++) pilot_fire_step(&s, &in, &ops);
        pat = s.pat; d = s.timer; fired = 1; pulses = 0;   /* the start tick: the pulse counter is open (0) or runs on from the last burst */
        for (t = 0; t < 200 && s.state == PF_BURSTING; t++) { /* the start tick was consumed by the loop above: count from the next */
            const int held = pilot_fire_step(&s, &in, &ops);
            if (s.state == PF_BURSTING) fired++;
            if (held & 1) pulses++;
            if (s.state == PF_PAUSING) S = s.timer;
        }
        if (pat == 0) {
            seen++;
            CHECK(d >= 30 && d <= 37 && fired == d, "normal burst: %d ticks set, %d fired", d, fired);
            CHECK(S >= 18 && S <= 24, "normal pause %d ticks", S);
            CHECK(pulses >= (d <= 32 ? 3 : 4) && pulses <= (d <= 32 ? 3 : 4) + 1, "8 tick pulses over a %d tick burst: %d after the first", d, pulses);
            if (pulses + 1 < pulse_min) pulse_min = pulses + 1;
            if (pulses + 1 > pulse_max) pulse_max = pulses + 1;
            if (d + S < cycle_lo) cycle_lo = d + S;
            if (d + S > cycle_hi) cycle_hi = d + S;
        }
        s.started = 0;
    }
    printf("normal bursts: %d seen, %d..%d pulses of 8 ticks, burst + pause %d..%d ticks\n", seen, pulse_min, pulse_max, cycle_lo, cycle_hi);
    CHECK(seen >= 5, "normal bursts seen: %d", seen);

    /* 3. the rod roll needs neither the strafe charge nor the alignment: the target exists, out of range, not aligned, no strafing: the rod is chosen on the first tick (delay 0), and the
     * burst at once when the target comes into range and aligned is the rod */
    pilot_fire_reset(&s); in = input(&p); in.in_range = 0; in.aligned = 0; in.strafe = 0; allow_value = 1;
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.next_sec == 1 && s.deny == 3 && s.special >= 300 && s.special <= 345, "rod chosen on the first tick without strafe or alignment (next %d deny %d delay %d ticks = 10..11.5 s)", s.next_sec, s.deny, s.special);
    int held_any = 0;
    for (t = 0; t < 400; t++) held_any |= pilot_fire_step(&s, &in, &ops);
    CHECK(!held_any && s.state == PF_NONE && s.next_sec == 1, "out of range: nothing fires, the rod waits (state %d)", s.state);
    in.in_range = 1; in.aligned = 1;
    int got_rod = 0, got_bolt = 0;
    for (t = 0; t < 4; t++) { const int h = pilot_fire_step(&s, &in, &ops); got_rod |= h == 2; got_bolt |= h & 1; }
    CHECK(got_rod && !got_bolt, "the burst after the roll fires the rod only");
    /* the deny attempts count down once per strafing charge that begins */
    s.timer = 0; s.state = PF_NONE; in.strafe = 1;
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.deny == 2, "a strafing charge began: 2 left (%d)", s.deny);
    in.strafe = 0; pilot_fire_step(&s, &in, &ops); in.strafe = 1; pilot_fire_step(&s, &in, &ops);
    CHECK(s.deny == 1, "the next charge: 1 left (%d)", s.deny);

    /* 4. the allow rule says no (a lone player on foot): no rod ever */
    pilot_fire_reset(&s); in = input(&p); allow_value = 0; int rods = 0;
    for (t = 0; t < 1800; t++) { in.strafe = t % 150 != 0; if (pilot_fire_step(&s, &in, &ops) & 2) rods++; }
    CHECK(rods == 0, "no rod when the allow rule fails (%d)", rods);
    allow_value = 1;

    /* 5. out of range or misaligned mid burst does NOT end the burst: it runs its D ticks, takes its pause, and only the next burst waits (hold_burst_start) */
    pilot_fire_reset(&s); in = input(&p); in.strafe = 0; allow_value = 0;
    for (t = 0; t < 10 && !s.started; t++) pilot_fire_step(&s, &in, &ops);
    const int d = s.timer;
    int fired = 1;   /* the start tick fired */
    in.aligned = 0; in.in_range = 0;
    for (t = 0; t < 200 && s.state == PF_BURSTING; t++) { pilot_fire_step(&s, &in, &ops); if (s.state == PF_BURSTING) fired++; }
    CHECK(fired == d && s.state == PF_PAUSING, "a burst of %d ticks ran on although the target left range and alignment (%d burst ticks, state %d)", d, fired, s.state);
    in.in_range = 1;   /* back in range, not aligned: the pause runs out and the machine waits */
    for (t = 0; t < 100; t++) pilot_fire_step(&s, &in, &ops);
    CHECK(s.state == PF_PAUSING && s.timer == 0, "pausing at timer 0 waits while misaligned (state %d)", s.state);
    in.aligned = 1;
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.state == PF_BURSTING && s.started, "aligned again: the next burst starts on that tick");
    in.aligned = 0; in.in_range = 0;
    for (t = 0; t < 200 && s.state == PF_BURSTING; t++) pilot_fire_step(&s, &in, &ops);
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.state == PF_NONE, "out of range after the burst: no fire decision, state none (%d)", s.state);

    /* 6. a real fire loss (no target): the burst runs out, then state none; the target back is holding, the burst a tick later (first burst delay [0,0]) */
    pilot_fire_reset(&s); in = input(&p); in.strafe = 0;
    for (t = 0; t < 10 && !s.started; t++) pilot_fire_step(&s, &in, &ops);
    in.exists = 0;
    for (t = 0; t < 100 && s.state == PF_BURSTING; t++) pilot_fire_step(&s, &in, &ops);
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.state == PF_NONE && s.target == PF_NO_TARGET, "target gone: state none (%d)", s.state);
    in.exists = 1;
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.state == PF_HOLDING && !s.started, "target back: holding first (state %d)", s.state);
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.state == PF_BURSTING && s.started, "the burst starts a tick later");

    /* 7. a target switched mid burst is ignored until the burst ends; the next burst starts with the clock at the pause length (< 30): the new target pattern */
    pilot_fire_reset(&s); in = input(&p); in.strafe = 0; allow_value = 0;
    for (t = 0; t < 400; t++) pilot_fire_step(&s, &in, &ops);
    for (t = 0; t < 400 && !s.started; t++) pilot_fire_step(&s, &in, &ops);
    CHECK(s.pat == 0, "an old target and a still ship: no pattern (%d)", s.pat);
    in.target = 6;
    pilot_fire_step(&s, &in, &ops);
    CHECK(s.target == 5 && s.clock > 30, "the switch mid burst is ignored (target %d, clock %d)", s.target, s.clock);
    for (t = 0; t < 100 && !(s.started); t++) pilot_fire_step(&s, &in, &ops);
    CHECK(s.target == 6 && s.clock >= 17 && s.clock <= 24 && s.pat == 1, "the next burst: target %d, clock %d (the pause length), pattern %d: new target", s.target, s.clock, s.pat);

    /* 8. moving pattern: an old target and speed over 1 wu per tick */
    pilot_fire_reset(&s); in = input(&p); in.strafe = 0; in.moving = 1; allow_value = 0;
    for (t = 0; t < 400 && !(s.started && s.clock >= 30); t++) pilot_fire_step(&s, &in, &ops);
    CHECK(s.pat == 2 && s.timer >= 22 && s.timer <= 28, "moving: pattern %d, burst %d ticks (x0.75: 22..28)", s.pat, s.timer);

    /* 9. reset */
    s.special = 99; s.deny = 3; s.next_sec = 1; s.state = PF_BURSTING;
    pilot_fire_reset(&s);
    CHECK(s.state == PF_NONE && s.special == 0 && s.deny == 0 && !s.next_sec && s.target == PF_NO_TARGET, "reset clears the state");
    printf("%d failures\n", failures);
    return failures != 0;
}
