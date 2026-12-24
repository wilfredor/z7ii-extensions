/* SPDX-License-Identifier: MIT */
#include "subject_af_types.h"
#define Z72_AF_FULL_FRAME
#include "../bird_af/bird_fixed_infer.h"
#include "head_weights.h"

static int bird_fixed_parallel(const int16_t *src,int16_t *dst,unsigned width,unsigned height,
                               const struct bird_fixed_layer *layer,int relu)
{
    (void)src;
    (void)dst;
    (void)width;
    (void)height;
    (void)layer;
    (void)relu;
    return 0;
}

static unsigned offset(int logit)
{
    /* Round 8 * sigmoid(logit / 512) to the nearest input pixel. */
    static const int16_t thresholds[]={-1386,-750,-403,-128,129,404,751,1387};
    unsigned pixel=0;
    while (pixel<8u && logit>=thresholds[pixel]) ++pixel;
    return pixel;
}

int z72_pet_af_infer(const unsigned char *image,const struct z72_subject_af_roi *roi,
                     struct z72_subject_af_hit *hit)
{
    bird_cascade_input(image,0,0,1,BIRD_BODY_W,BIRD_BODY_H,8);
    bird_cascade_forward(BIRD_BODY_W,BIRD_BODY_H,pet_layers);
    int best=PET_GATE_Q9-1;
    unsigned center_x=0,center_y=0,width=0,height=0;
    for (unsigned y=0;y<BIRD_BODY_H;++y) for (unsigned x=0;x<BIRD_BODY_W;++x) {
        const int16_t *v=bird_cascade_output+8*(y*BIRD_BODY_W+x);
        if (v[0]<=best) continue;
        unsigned px=bird_fixed_clamp(8*x+offset(v[1]),0,BIRD_FRAME_W-1);
        unsigned py=bird_fixed_clamp(8*y+offset(v[2]),0,BIRD_FRAME_H-1);
        if (!z72_subject_af_contains(roi,px,py)) continue;
        best=v[0];
        center_x=px;
        center_y=py;
        width=bird_cascade_extent(v[3]);
        height=bird_cascade_extent(v[4]);
    }
    if (best<PET_GATE_Q9 || width>=BIRD_FRAME_W || height>=BIRD_FRAME_H) return 0;
    *hit=(struct z72_subject_af_hit){
        z72_subject_af_fraction(center_x,BIRD_FRAME_W),z72_subject_af_fraction(center_y,BIRD_FRAME_H),
        z72_subject_af_fraction(width,BIRD_FRAME_W),z72_subject_af_fraction(height,BIRD_FRAME_H)
    };
    return 1;
}
