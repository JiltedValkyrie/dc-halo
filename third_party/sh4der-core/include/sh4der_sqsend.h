/*
   ███████╗████████╗ ██████╗ ██████╗ ███████╗     ██████╗ ██╗   ██╗███████╗██╗   ██╗███████╗
   ██╔════╝╚══██╔══╝██╔═══██╗██╔══██╗██╔════╝    ██╔═══██╗██║   ██║██╔════╝██║   ██║██╔════╝
   ███████╗   ██║   ██║   ██║██████╔╝█████╗      ██║   ██║██║   ██║█████╗  ██║   ██║█████╗
   ╚════██║   ██║   ██║   ██║██╔══██╗██╔══╝      ██║▄▄ ██║██║   ██║██╔══╝  ██║   ██║██╔══╝
   ███████║   ██║   ╚██████╔╝██║  ██║███████╗    ╚██████╔╝╚██████╔╝███████╗╚██████╔╝███████╗
   ╚══════╝   ╚═╝    ╚═════╝ ╚═╝  ╚═╝╚══════╝     ╚══▀▀═╝  ╚═════╝ ╚══════╝ ╚═════╝ ╚══════╝
   ███████╗███████╗███╗   ██╗██████╗
   ██╔════╝██╔════╝████╗  ██║██╔══██╗
   ███████╗█████╗  ██╔██╗ ██║██║  ██║
   ╚════██║██╔══╝  ██║╚██╗██║██║  ██║
   ███████║███████╗██║ ╚████║██████╔╝
   ╚══════╝╚══════╝╚═╝  ╚═══╝╚═════╝

   SH4DER-PVR: direct store-queue vertex submission (thin forward to SH4ZAM-DCE shz_dce_sqsend.h)

   include/sh4der_sqsend.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (see its LICENSE); nothing of KallistiOS is copied or changed.

   Measurements and recommended settings: wiki/methods/sq-vertex-submit.md
   Start with: pack textured vertices into 32-byte shz_dce_sqsend_gvtx_t (1 SH-4 OC line) and
               untextured vertices into 16-byte shz_dce_sqsend_mvtx_t (2 per OC line), then submit
               strips inside pvr_list_begin()..pvr_list_end() with shz_dce_sqsend_begin /
               _ground_aos / _model_aos / _end, or the sh4der_sqsend_* aliases below. For 32-byte
               records (shz_dce_sqsend_rec_t, flags word set): _ground, _model_batch (many strips
               of one length), _model, and _rec_put_c (one record under a given command word, the
               queue flushed by KallistiOS's sq_flush; the record on a multiple of 4 is enough).
               Every sender alias is Dreamcast only.
   Status:     console byte check MEASURED, timings VOID: wiki/methods/sq-vertex-submit.md.
   Do:         send the compiled pvr_poly_hdr_t before calling sh4der_sqsend_begin(), keep the hot
               strip loop inline (fits well inside the 8 KB SH-4 I-cache), and call
               sh4der_sqsend_end() before any KallistiOS pvr_prim / pvr_dr_* call or pvr_list_end().
               With the record senders, every record but a strip's last holds PVR_CMD_VERTEX (a 0
               word ends the whole list), unless SHZ_DCE_SQSEND_STAMP is 1.
   Do not:     call outside pvr_list_begin()..pvr_list_end(), or in a vertex-DMA list: KallistiOS
               points the store queues at the TA (QACR0 = QACR1 = 0x10, sq_lock in pvr_scene.c) for
               a direct list only, and in a DMA list they still name the last store-queue user's
               target (a texture upload: video memory). A debug build checks it in
               shz_dce_sqsend_begin. Do not mix with buffered ta_run records without flushing them.
   Maturity:   PROTOTYPE v0.3 (backed by shz_dce_sqsend.h v0.13; the C senders ran on a console)
   Needs:      SH4ZAM-DCE (<sh4zam_dce/shz_dce_sqsend.h>) and SH4ZAM (<sh4zam/shz_sh4zam.h>: uses
               SHZ_PREFETCH and shz_dcache_alloc_line directly). On Dreamcast: <dc/pvr.h> and
               <dc/sq.h>. On a host, SH4ZAM's software back end: the types, the packers and the
               plain C references (sh4der_sqsend_*_ref) build there; the senders do not.
*/

#ifndef SH4DER_SQSEND_H
#define SH4DER_SQSEND_H

#include <sh4zam_dce/shz_dce_sqsend.h>

#define SH4DER_SQSEND_CMD_VTX SHZ_DCE_SQSEND_CMD_VTX
#define SH4DER_SQSEND_CMD_EOL SHZ_DCE_SQSEND_CMD_EOL

typedef shz_dce_sqsend_gvtx_t sh4der_sqsend_gvtx_t;
typedef shz_dce_sqsend_mvtx_t sh4der_sqsend_mvtx_t;
typedef shz_dce_sqsend_rec_t  sh4der_sqsend_rec_t;
typedef shz_dce_sqsend_ref_t  sh4der_sqsend_ref_t;

#define sh4der_sqsend_pack_ground       shz_dce_sqsend_pack_ground
#define sh4der_sqsend_pack_model        shz_dce_sqsend_pack_model
#define sh4der_sqsend_pack_ground_rec   shz_dce_sqsend_pack_ground_rec
#define sh4der_sqsend_pack_model_rec    shz_dce_sqsend_pack_model_rec
#define sh4der_sqsend_ref_init          shz_dce_sqsend_ref_init
#define sh4der_sqsend_ref_emit          shz_dce_sqsend_ref_emit
#define sh4der_sqsend_ground_ref        shz_dce_sqsend_ground_ref
#define sh4der_sqsend_model_ref         shz_dce_sqsend_model_ref
#define sh4der_sqsend_ground_aos_ref    shz_dce_sqsend_ground_aos_c
#define sh4der_sqsend_model_aos_ref     shz_dce_sqsend_model_aos_c

#ifdef _arch_dreamcast
#define sh4der_sqsend_begin             shz_dce_sqsend_begin
#define sh4der_sqsend_end               shz_dce_sqsend_end
#define sh4der_sqsend_vtx               shz_dce_sqsend_vtx
#define sh4der_sqsend_vtx_col           shz_dce_sqsend_vtx_col
#define sh4der_sqsend_ground            shz_dce_sqsend_ground
#define sh4der_sqsend_model             shz_dce_sqsend_model
#define sh4der_sqsend_ground_aos        shz_dce_sqsend_ground_aos
#define sh4der_sqsend_model_aos         shz_dce_sqsend_model_aos
#define sh4der_sqsend_model_batch       shz_dce_sqsend_model_batch
#define sh4der_sqsend_rec_put_c         shz_dce_sqsend_rec_put_c
#endif

#endif /* SH4DER_SQSEND_H */
