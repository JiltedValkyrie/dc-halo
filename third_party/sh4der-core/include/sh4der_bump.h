/*
   DEPRECATED: Include sh4der_normalmap.h and its sh4der_normalmap_* names; this
   header only maps the old sh4der_bump_* and SH4DER_BUMP_* names onto them so a client that has not moved still builds.
   wiki/effects/normalmap.md

   SH4DER-PVR: normal map lighting, the old header name

   sh4der_bump.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

#ifndef SH4DER_BUMP_H
#define SH4DER_BUMP_H

#include "sh4der_normalmap.h"

#define SH4DER_BUMP_HALF_PI  SH4DER_NORMALMAP_HALF_PI
#define SH4DER_BUMP_TWO_PI   SH4DER_NORMALMAP_TWO_PI
#define SH4DER_BUMP_MAX_FAN  SH4DER_NORMALMAP_MAX_FAN
#define SH4DER_BUMP_STRENGTH SH4DER_NORMALMAP_STRENGTH

#define sh4der_bump_frame_t        sh4der_normalmap_frame_t
#define sh4der_bump_vert_t         sh4der_normalmap_vert_t
#define sh4der_bump_frame          sh4der_normalmap_frame
#define sh4der_bump_vert           sh4der_normalmap_vert

#define sh4der_bump_frame_flip     sh4der_normalmap_frame_flip
#define sh4der_bump_from_height    sh4der_normalmap_from_height
#define sh4der_bump_grey_palette   sh4der_normalmap_grey_palette
#define sh4der_bump_normal_at      sh4der_normalmap_normal_at
#define sh4der_bump_normal_decode  sh4der_normalmap_normal_decode
#define sh4der_bump_send_fan       sh4der_normalmap_send_fan
#define sh4der_bump_send_header    sh4der_normalmap_send_header
#define sh4der_bump_submit_fan     sh4der_normalmap_submit_fan
#define sh4der_bump_texel          sh4der_normalmap_texel
#define sh4der_bump_toward         sh4der_normalmap_toward
#define sh4der_bump_twiddle        sh4der_normalmap_twiddle
#define sh4der_bump_vertex_light   sh4der_normalmap_vertex_light

#endif
