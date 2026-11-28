/* SH4ZAM-DCE: single-sided BSP3D sphere descent

   shz_dce_bsp.h
   Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam).
   Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
   MIT License: see ../../LICENSE.
*/

/** \file    shz_dce_bsp.h
    \brief   Single-sided descent of a solid-leaf 3D BSP tree for a sphere query.

    Each node is three uint32_t words: { plane_index, back_child, front_child }.
    A child with bit 31 set is a leaf (0xFFFFFFFF is solid); otherwise it is an
    internal node index in [0, node_count).
    Each plane is four floats { a, b, c, d } with signed distance
    a*x + b*y + c*z - d.

    Inputs:
      - nodes:       array of 3*node_count uint32_t words, 4-byte aligned.
      - node_count:  number of internal nodes.
      - planes:      array of 4*plane_count floats, 4-byte aligned.
      - plane_count: number of planes.
      - ni:          starting node index (may already have bit 31 set).
      - center:      three floats { x, y, z }, 4-byte aligned.
      - radius:      sphere radius (>= 0).
      - max_depth:   maximum internal nodes to visit before returning 0xFFFFFFFF.
      - out_visited: optional pointer receiving the number of internal nodes
                     evaluated (may be NULL).

    What it leaves behind:
      - XMTRX is untouched. Only caller-saved FPU registers (fr0..fr11) are used.

    Alignment:
      - nodes, planes, center must be 4-byte aligned (asserted in debug builds).
      - Only 32-bit aligned loads (mov.l / fmov.s) are issued on the SH-4.

    Error bound:
      - On the SH-4, plane distance is evaluated with one FIPR instruction:
        fipr fv8, fv4 where fv8 = (cx, cy, cz, -1.0f) and fv4 = (a, b, c, d).
        Maximum error is (P + |R|) * 2^-21 (4 ulp at 1.0), where
        P = max(|a*cx|, |b*cy|, |c*cz|, |d|) and R is the exact distance.
      - A sphere whose plane distance lies within (P + |R|) * 2^-21 of +radius or
        -radius may classify as split vs single-sided differently from scalar
        FMAs.

    Bit-identical to scalar FMAs: NO (FIPR rounds once instead of three times).
    Never use where bit-exact reproduction of scalar plane tests is required.

    Version: v0.10
*/

#ifndef SHZ_DCE_BSP_H
#define SHZ_DCE_BSP_H

#include "shz_dce_cdefs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Software / plain-C reference for shz_dce_bsp_descend_single(). */
SHZ_INLINE uint32_t shz_dce_bsp_descend_single_c(
    const uint32_t *SHZ_RESTRICT nodes, uint32_t node_count,
    const float *SHZ_RESTRICT planes, uint32_t plane_count,
    uint32_t ni, const float *SHZ_RESTRICT center, float radius,
    int max_depth, uint32_t *out_visited) SHZ_NOEXCEPT
{
    uint32_t visited = 0u;
    int depth = 0;
    const shz_vec4_t c4 = shz_vec4_init(center[0], center[1], center[2], -1.0f);

    SHZ_DCE_ASSERT_ALIGNED(nodes, 4);
    SHZ_DCE_ASSERT_ALIGNED(planes, 4);
    SHZ_DCE_ASSERT_ALIGNED(center, 4);

    while (!(ni & 0x80000000u)) {
        const uint32_t *nd;
        const float *pl;
        uint32_t pidx;
        float dist;
        int reaches_second, child;

        if (ni >= node_count || depth++ >= max_depth) {
            ni = 0xFFFFFFFFu;
            break;
        }
        visited++;
        nd = nodes + 3u * (size_t)ni;
        pidx = nd[0];
        if (pidx >= plane_count) {
            ni = 0xFFFFFFFFu;
            break;
        }
        pl = planes + 4u * (size_t)pidx;
        dist = shz_vec4_dot(shz_vec4_init(pl[0], pl[1], pl[2], pl[3]), c4);
        reaches_second = dist < radius;
        child = dist > -radius;
        if (child && reaches_second)
            break;
        ni = nd[1 + child];
    }
    if (out_visited)
        *out_visited = visited;
    return ni;
}

#if SHZ_DCE_SH4
/** \brief SH-4 FIPR single-sided BSP descent kernel.
    Keeps fv8 = (cx, cy, cz, -1.0f), fr0 = +radius, fr1 = -radius, nodes, and planes
    in registers across the entire single-sided walk, issuing FIPR + PREF per node. */
SHZ_INLINE uint32_t shz_dce_bsp_descend_single_sh4(
    const uint32_t *SHZ_RESTRICT nodes, uint32_t node_count,
    const float *SHZ_RESTRICT planes, uint32_t plane_count,
    uint32_t ni, const float *SHZ_RESTRICT center, float radius,
    int max_depth, uint32_t *out_visited) SHZ_NOEXCEPT
{
    uint32_t rem, visited = 0u;
    uint32_t t0, t1, t2;

    SHZ_DCE_ASSERT_ALIGNED(nodes, 4);
    SHZ_DCE_ASSERT_ALIGNED(planes, 4);
    SHZ_DCE_ASSERT_ALIGNED(center, 4);

    if (ni & 0x80000000u) {
        if (out_visited)
            *out_visited = 0u;
        return ni;
    }
    if (max_depth <= 0) {
        if (out_visited)
            *out_visited = 0u;
        return 0xFFFFFFFFu;
    }
    rem = (uint32_t)max_depth + 1u;

    __asm__ volatile(
        "fmov.s  @%[c]+, fr8\n\t"
        "fmov.s  @%[c]+, fr9\n\t"
        "fmov.s  @%[c], fr10\n\t"
        "fldi1   fr11\n\t"
        "fneg    fr11\n\t"
        "fmov    %[rp], fr0\n\t"
        "fmov    %[rp], fr1\n\t"
        "fneg    fr1\n\t"
        "1:\n\t"
        "cmp/pz  %[ni]\n\t"
        "bf      9f\n\t"
        "cmp/hs  %[nc], %[ni]\n\t"
        "bt      8f\n\t"
        "dt      %[rem]\n\t"
        "bt      8f\n\t"
        "add     #1, %[vis]\n\t"
        "mov     %[ni], %[t0]\n\t"
        "add     %[t0], %[t0]\n\t"
        "add     %[ni], %[t0]\n\t"
        "shll2   %[t0]\n\t"
        "add     %[nd], %[t0]\n\t"
        "mov.l   @%[t0], %[t1]\n\t"
        "cmp/hs  %[pc], %[t1]\n\t"
        "bt      8f\n\t"
        "shll2   %[t1]\n\t"
        "shll2   %[t1]\n\t"
        "add     %[pl], %[t1]\n\t"
        "fmov.s  @%[t1]+, fr4\n\t"
        "fmov.s  @%[t1]+, fr5\n\t"
        "fmov.s  @%[t1]+, fr6\n\t"
        "fmov.s  @%[t1], fr7\n\t"
        "fipr    fv8, fv4\n\t"
        "fcmp/gt fr7, fr0\n\t"
        "bf.s    2f\n\t"
        "mov.l   @(8, %[t0]), %[t2]\n\t"
        "fcmp/gt fr1, fr7\n\t"
        "bt      9f\n\t"
        "mov.l   @(4, %[t0]), %[t2]\n\t"
        "2:\n\t"
        "mov     %[t2], %[ni]\n\t"
        "cmp/pz  %[ni]\n\t"
        "bf      9f\n\t"
        "cmp/hs  %[nc], %[ni]\n\t"
        "bt      8f\n\t"
        "mov     %[ni], %[t1]\n\t"
        "add     %[t1], %[t1]\n\t"
        "add     %[ni], %[t1]\n\t"
        "shll2   %[t1]\n\t"
        "add     %[nd], %[t1]\n\t"
        "pref    @%[t1]\n\t"
        "bra     1b\n\t"
        "nop\n\t"
        "8:\n\t"
        "mov     #-1, %[ni]\n\t"
        "9:\n\t"
        : [ni] "+r" (ni), [rem] "+r" (rem), [vis] "+r" (visited), [c] "+r" (center),
          [t0] "=&r" (t0), [t1] "=&r" (t1), [t2] "=&r" (t2)
        : [nd] "r" (nodes), [nc] "r" (node_count), [pl] "r" (planes), [pc] "r" (plane_count),
          [rp] "f" (radius)
        : "fr0", "fr1", "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "t"
    );
    if (out_visited)
        *out_visited = visited;
    return ni;
}
#endif

/** \brief Descend single-sided nodes of a 3D BSP tree for a sphere (center, radius).
    Stops and returns the first split node (-radius < dist < +radius), a leaf (bit 31 set),
    or 0xFFFFFFFF on solid / out-of-bounds / depth limit. */
SHZ_INLINE uint32_t shz_dce_bsp_descend_single(
    const uint32_t *SHZ_RESTRICT nodes, uint32_t node_count,
    const float *SHZ_RESTRICT planes, uint32_t plane_count,
    uint32_t ni, const float *SHZ_RESTRICT center, float radius,
    int max_depth, uint32_t *out_visited) SHZ_NOEXCEPT
{
#if SHZ_DCE_SH4
    return shz_dce_bsp_descend_single_sh4(nodes, node_count, planes, plane_count, ni, center, radius, max_depth, out_visited);
#else
    return shz_dce_bsp_descend_single_c(nodes, node_count, planes, plane_count, ni, center, radius, max_depth, out_visited);
#endif
}

/** \brief Software / plain-C reference for shz_dce_bsp_descend_segment().
    Descends single-sided nodes of a 3D BSP tree for segment [p1, p2] (or a single point when p2 == p1).
    Stops and returns the first split node (d1 < 0) != (d2 < 0), a leaf (bit 31 set),
    or 0xFFFFFFFF on solid / out-of-bounds / depth limit.
    Error bound on SH-4: (P + |R|) * 2^-21 (4 ulp at 1.0) per endpoint from FIPR; not bit-identical to scalar FMAs. */
SHZ_INLINE uint32_t shz_dce_bsp_descend_segment_c(
    const uint32_t *SHZ_RESTRICT nodes, uint32_t node_count,
    const float *SHZ_RESTRICT planes, uint32_t plane_count,
    uint32_t ni, const float *p1, const float *p2,
    int max_depth, uint32_t *out_visited) SHZ_NOEXCEPT
{
    uint32_t visited = 0u;
    int depth = 0;
    const shz_vec4_t v1 = shz_vec4_init(p1[0], p1[1], p1[2], -1.0f);
    const shz_vec4_t v2 = shz_vec4_init(p2[0], p2[1], p2[2], -1.0f);

    SHZ_DCE_ASSERT_ALIGNED(nodes, 4);
    SHZ_DCE_ASSERT_ALIGNED(planes, 4);
    SHZ_DCE_ASSERT_ALIGNED(p1, 4);
    SHZ_DCE_ASSERT_ALIGNED(p2, 4);

    while (!(ni & 0x80000000u)) {
        const uint32_t *nd;
        const float *pl;
        uint32_t pidx;
        shz_vec4_t pv;
        float d1, d2;
        int s1, s2;

        if (ni >= node_count || depth++ >= max_depth) {
            ni = 0xFFFFFFFFu;
            break;
        }
        visited++;
        nd = nodes + 3u * (size_t)ni;
        pidx = nd[0];
        if (pidx >= plane_count) {
            ni = 0xFFFFFFFFu;
            break;
        }
        pl = planes + 4u * (size_t)pidx;
        pv = shz_vec4_init(pl[0], pl[1], pl[2], pl[3]);
        d1 = shz_vec4_dot(pv, v1);
        d2 = shz_vec4_dot(pv, v2);
        s1 = d1 < 0.0f;
        s2 = d2 < 0.0f;
        if (s1 != s2)
            break;
        ni = s1 ? nd[1] : nd[2];
    }
    if (out_visited)
        *out_visited = visited;
    return ni;
}

#if SHZ_DCE_SH4
/** \brief SH-4 FIPR single-sided BSP segment descent kernel.
    Keeps fv8 = (p1x, p1y, p1z, -1.0f) and fv0 = (p2x, p2y, p2z, -1.0f) in caller-saved FPU
    registers across the entire single-sided walk, issuing 2x FIPR + PREF per node.
    XMTRX untouched, 0 fpscr changes, 4-byte aligned loads only. */
SHZ_INLINE uint32_t shz_dce_bsp_descend_segment_sh4(
    const uint32_t *SHZ_RESTRICT nodes, uint32_t node_count,
    const float *SHZ_RESTRICT planes, uint32_t plane_count,
    uint32_t ni, const float *p1, const float *p2,
    int max_depth, uint32_t *out_visited) SHZ_NOEXCEPT
{
    uint32_t rem, visited = 0u;
    uint32_t t0, t1, t2;

    SHZ_DCE_ASSERT_ALIGNED(nodes, 4);
    SHZ_DCE_ASSERT_ALIGNED(planes, 4);
    SHZ_DCE_ASSERT_ALIGNED(p1, 4);
    SHZ_DCE_ASSERT_ALIGNED(p2, 4);

    if (ni & 0x80000000u) {
        if (out_visited)
            *out_visited = 0u;
        return ni;
    }
    if (max_depth <= 0) {
        if (out_visited)
            *out_visited = 0u;
        return 0xFFFFFFFFu;
    }
    rem = (uint32_t)max_depth + 1u;

    __asm__ volatile(
        "fmov.s  @%[p1]+, fr8\n\t"
        "fmov.s  @%[p1]+, fr9\n\t"
        "fmov.s  @%[p1], fr10\n\t"
        "fldi1   fr11\n\t"
        "fneg    fr11\n\t"
        "fmov.s  @%[p2]+, fr0\n\t"
        "fmov.s  @%[p2]+, fr1\n\t"
        "fmov.s  @%[p2], fr2\n\t"
        "fldi1   fr3\n\t"
        "fneg    fr3\n\t"
        "1:\n\t"
        "cmp/pz  %[ni]\n\t"
        "bf      9f\n\t"
        "cmp/hs  %[nc], %[ni]\n\t"
        "bt      8f\n\t"
        "dt      %[rem]\n\t"
        "bt      8f\n\t"
        "add     #1, %[vis]\n\t"
        "mov     %[ni], %[t0]\n\t"
        "add     %[t0], %[t0]\n\t"
        "add     %[ni], %[t0]\n\t"
        "shll2   %[t0]\n\t"
        "add     %[nd], %[t0]\n\t"
        "mov.l   @%[t0], %[t1]\n\t"
        "cmp/hs  %[pc], %[t1]\n\t"
        "bt      8f\n\t"
        "shll2   %[t1]\n\t"
        "shll2   %[t1]\n\t"
        "add     %[pl], %[t1]\n\t"
        "fmov.s  @%[t1]+, fr4\n\t"
        "fmov.s  @%[t1]+, fr5\n\t"
        "fmov.s  @%[t1]+, fr6\n\t"
        "fmov.s  @%[t1], fr7\n\t"
        "fipr    fv4, fv8\n\t"
        "fipr    fv0, fv4\n\t"
        "fldi0   fr4\n\t"
        "fcmp/gt fr11, fr4\n\t"
        "movt    %[t1]\n\t"
        "fcmp/gt fr7, fr4\n\t"
        "movt    %[t2]\n\t"
        "fldi1   fr11\n\t"
        "fneg    fr11\n\t"
        "cmp/eq  %[t1], %[t2]\n\t"
        "bf      9f\n\t"
        "shll2   %[t1]\n\t"
        "sub     %[t1], %[t0]\n\t"
        "mov.l   @(8, %[t0]), %[ni]\n\t"
        "cmp/pz  %[ni]\n\t"
        "bf      9f\n\t"
        "cmp/hs  %[nc], %[ni]\n\t"
        "bt      8f\n\t"
        "mov     %[ni], %[t1]\n\t"
        "add     %[t1], %[t1]\n\t"
        "add     %[ni], %[t1]\n\t"
        "shll2   %[t1]\n\t"
        "add     %[nd], %[t1]\n\t"
        "pref    @%[t1]\n\t"
        "bra     1b\n\t"
        "nop\n\t"
        "8:\n\t"
        "mov     #-1, %[ni]\n\t"
        "9:\n\t"
        : [ni] "+r" (ni), [rem] "+r" (rem), [vis] "+r" (visited),
          [p1] "+r" (p1), [p2] "+r" (p2),
          [t0] "=&r" (t0), [t1] "=&r" (t1), [t2] "=&r" (t2)
        : [nd] "r" (nodes), [nc] "r" (node_count), [pl] "r" (planes), [pc] "r" (plane_count)
        : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "t"
    );
    if (out_visited)
        *out_visited = visited;
    return ni;
}
#endif

/** \brief Descend single-sided nodes of a 3D BSP tree for segment [p1, p2] (or point when p2 == p1).
    Stops and returns the first split node (d1 < 0) != (d2 < 0), a leaf (bit 31 set),
    or 0xFFFFFFFF on solid / out-of-bounds / depth limit. */
SHZ_INLINE uint32_t shz_dce_bsp_descend_segment(
    const uint32_t *SHZ_RESTRICT nodes, uint32_t node_count,
    const float *SHZ_RESTRICT planes, uint32_t plane_count,
    uint32_t ni, const float *p1, const float *p2,
    int max_depth, uint32_t *out_visited) SHZ_NOEXCEPT
{
#if SHZ_DCE_SH4
    return shz_dce_bsp_descend_segment_sh4(nodes, node_count, planes, plane_count, ni, p1, p2, max_depth, out_visited);
#else
    return shz_dce_bsp_descend_segment_c(nodes, node_count, planes, plane_count, ni, p1, p2, max_depth, out_visited);
#endif
}

#ifdef __cplusplus
}
#endif

#endif /* SHZ_DCE_BSP_H */
