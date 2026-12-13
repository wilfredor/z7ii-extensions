/* SPDX-License-Identifier: MIT */
/* Internal interfaces shared between core files. */
#ifndef PS_INTERNAL_H
#define PS_INTERNAL_H

#include "ps_core.h"
#include "ps_fixed.h"

/* Evaluate frame displacement at reference raw position (x, y) (integer raw px).
 * Bilinear interpolation of the node grid (nodes clamp at the edges), or the affine
 * model when field_model == 0/1 was used (ps_align stores the model's values into the
 * nodes too, so this function never needs to know). Output Q8. Defined in ps_align.c. */
void ps_field_eval(const ps_field *f, int32_t x, int32_t y, int32_t *dx_q8, int32_t *dy_q8);

/* Bounds of the displacement over the whole field (Q8), for computing read windows. */
void ps_field_bounds(const ps_field *f, int32_t *min_dx, int32_t *max_dx,
                     int32_t *min_dy, int32_t *max_dy);

/* Noise model on black-subtracted 14-bit DN: var = alpha*x + beta.
 * Estimated in ps_align.c from the reference (green-pair differences per brightness bin)
 * unless given in params. Stored in the job-private state below. */
typedef struct ps_noise {
    uint32_t alpha_q16;   /* DN per DN, Q16      */
    uint32_t beta_q8;     /* DN^2, Q8            */
} ps_noise;

/* Private per-job state carried from ps_align to ps_merge; ps_align allocates it from the
 * arena and stores it in job->state. Implementations may append fields. */
typedef struct ps_state {
    ps_noise noise;       /* merge: consensus fit, alpha capped at 4 x phys alpha    */
    ps_noise noise_fit;   /* consensus fit before the cap (diagnostics)               */
    ps_noise align_noise; /* alignment weights: least squares through all bins        */
    ps_noise phys;        /* Z 7II profile at the reference ISO, cap of align_noise and of noise.alpha
                           * (zero when the model is given in params)                */
    uint32_t align_capped;/* 1 if the node weights used the capped align_noise        */
    uint32_t noise_capped;/* 1 if the cap lowered alpha of the merge model             */
    uint32_t snr_q8;      /* reference SNR estimate (mean / noise std), Q8 */
} ps_state;

PS_INLINE ps_state *ps_job_state(ps_job *job) { return (ps_state *)job->state; }

/* Profiling helpers (no-ops when job->profile == 0). */
uint32_t ps_prof_begin(const ps_job *job);
void ps_prof_end(const ps_job *job, enum ps_stage stage, uint32_t t0);

/* Read wrapper that does profiling and byte counting. */
int ps_read(ps_job *job, unsigned frame, int y0, unsigned rows, uint16_t *dst);

/* Arena bytes needed by each pass (upper bounds), summed by ps_job_memory(). */
size_t ps_align_memory(const ps_params *p, unsigned frames, const ps_frame_info *info);
size_t ps_merge_memory(const ps_params *p, unsigned frames, const ps_frame_info *info);

/* Appended by ps_align.c. Allocate the node arrays of a field from the arena (zeroed) with
 * node (0,0) at raw (left, top). The storage carries a small hidden header just before
 * dx_q8 that ps_field_eval() uses to map raw coordinates to nodes, so any field that is
 * passed to ps_field_eval() must be created by ps_align() or by this function.
 * centre_x/centre_y: centre of the affine model (left + width/2, top + height/2). */
int ps_field_alloc(ps_field *f, ps_arena *a, uint32_t nodes_x, uint32_t nodes_y, uint32_t step,
                   int32_t left, int32_t top, int32_t centre_x, int32_t centre_y);

#endif
