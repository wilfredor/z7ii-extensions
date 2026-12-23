/* SPDX-License-Identifier: MIT */
#ifndef PORTRAIT_JOINT_DETECT_H
#define PORTRAIT_JOINT_DETECT_H
#include "subject_af_peer.h"
#include "face_af_inference.h"
#include "head_smlad.h"
#include "gates.inc"
#include "head_dim.inc"

enum { PORTRAIT_TAG=0x33524650u, PORTRAIT_DIM_REQUEST=0x334d4944u,
       PORTRAIT_DEEP_REQUEST=0x324d4944u, PORTRAIT_MID_REQUEST=0x314d4944u,
       PORTRAIT_HEAD=1, PORTRAIT_FACE, PORTRAIT_FACE_CHECK };

static _Alignas(64) struct face_workspace joint_workspace;
#include "fpn.h"
#if defined(Z72_SUBJECT_AF_SLAVE) && defined(Z72_BIRD_S4)
#include "joint/parallel.h"
#endif

static int joint_encode(const unsigned char *pixels)
{
    struct face_workspace *work=&joint_workspace;
    unsigned w=FACE_NET_WIDTH,h=FACE_NET_HEIGHT;
    face_zero_border(work->odd,w,h,1);
    for (unsigned y=0;y<h;++y) {
        const unsigned char *p=pixels+2*y*FACE_IMAGE_WIDTH;
        int16_t *out=work->odd+(y+1)*(w+2)+1;
        for (unsigned x=0;x<w;++x,p+=2)
            out[x]=((p[0]+p[1]+p[FACE_IMAGE_WIDTH]+p[FACE_IMAGE_WIDTH+1]+2)>>2)-128;
    }
    for (unsigned i=0;i<5;++i) {
        const struct face_layer *l=&face_layers[i];
        const int16_t *src=i%2 ? work->even : work->odd;
        int16_t *dst=i%2 ? work->odd : work->even;
        unsigned shift=l->stride-1;
        face_zero_border(dst,w>>shift,h>>shift,l->outputs);
#if defined(Z72_SUBJECT_AF_SLAVE) && defined(Z72_BIRD_S4)
        if (!joint_layer(i,src,w,h,dst)) return 0;
#else
        portrait_conv(i,l,src,w,h,dst);
#endif
        if (i==1) fpn_save();
        w>>=shift;
        h>>=shift;
    }
    fpn_border();
    for (unsigned i=FPN_FUSE;i<=FPN_SMOOTH;++i) {
#if defined(Z72_SUBJECT_AF_SLAVE) && defined(Z72_BIRD_S4)
        if (!joint_layer(i,0,48,32,0)) return 0;
#else
        for (unsigned y=0;y<32;++y) fpn_row(i,y);
#endif
    }
    return 1;
}

/* A single padded 24x16 tensor feeds both groups of five INT8 output filters. */
static int coarse_pick(const struct z72_subject_af_roi *roi,unsigned offset,
                      const int gates[3],const int *delta,struct face_hit *box)
{
    const struct face_layer *out=&face_layers[5];
    int peak=-0x7fffffff;
    const int16_t *best=0;
    unsigned bx=0,by=0;
    int floor=gates[0]<gates[1] ? gates[0] : gates[1];
    if (gates[2]<floor) floor=gates[2];
    for (unsigned y=0;y<16;++y) {
        const int16_t *p=joint_workspace.even+((y+1)*26+1)*out->inputs;
        for (unsigned x=0;x<24;++x,p+=out->inputs) {
            int score=face_output(out,p,offset);
            if (score<=peak || score<floor) continue;
            unsigned cx,cy;
            if (delta) {
                int dx=face_clamp(face_output(out,p,offset+1)+delta[0],-128,128);
                int dy=face_clamp(face_output(out,p,offset+2)+delta[1],-128,128);
                cx=face_clamp((int)x*16+8+(dx>>4),0,383);
                cy=face_clamp((int)y*16+8+(dy>>4),0,255);
            } else {
                cx=face_center(out,p,offset+1,x,384);
                cy=face_center(out,p,offset+2,y,256);
            }
            if (!z72_subject_af_contains(roi,cx,cy)) continue;
            best=p; bx=cx; by=cy; peak=score;
        }
    }
    if (!best) return 0;
    unsigned a=face_clamp(face_output(out,best,offset+3)+(delta ? delta[2] : 0),0,256);
    unsigned b=face_clamp(face_output(out,best,offset+4)+(delta ? delta[3] : 0),0,256);
    unsigned w=2*face_clamp((a*a*384)>>17,0,face_clamp(383-bx,0,bx));
    unsigned h=2*face_clamp((b*b*256)>>17,0,face_clamp(255-by,0,by));
    unsigned side=w<h ? w : h;
    *box=(struct face_hit){bx,by,w,h,peak};
    return side>=2 && peak>=gates[side<16 ? 0 : side<32 ? 1 : 2];
}

static int joint_usable(const struct face_hit *box)
{
    return box->width>=16 && box->width<=128 && box->height>=2 && box->height<=192;
}

static int joint_pick(const struct z72_subject_af_roi *roi,unsigned off,
                      const int gates[3],const int fine_gates[2],struct face_hit *box)
{
    if (coarse_pick(roi,off,gates,0,box) && joint_usable(box)) return 1;
    return fpn_pick(roi,off,fine_gates,0,box);
}

static int joint_boxes_agree(const struct face_hit *c,const struct face_hit *f)
{
    unsigned w=c->width<f->width ? c->width : f->width;
    unsigned h=c->height<f->height ? c->height : f->height;
    unsigned dx=(unsigned)(c->x>f->x ? c->x-f->x : f->x-c->x);
    unsigned dy=(unsigned)(c->y>f->y ? c->y-f->y : f->y-c->y);
    return 4*dx<=w && 4*dy<=h && c->width<=2*w && f->width<=2*w &&
           c->height<=2*h && f->height<=2*h;
}

static int joint_pick_head(const struct z72_subject_af_roi *roi,unsigned profile,struct face_hit *box)
{
    if (profile<2)
        return joint_pick(roi,0,profile ? coarse_dim_head : head_gates,
                                profile ? fine_dim_head : fine_head,box);

    const struct portrait_dim_profile *p=&portrait_dim_profiles[profile-2];
    struct face_hit coarse,fine;
    static const int coarse_floor[3]={-4096,-4096,-4096};
    static const int fine_floor[2]={-4096,-4096};
    int c=coarse_pick(roi,0,coarse_floor,p->coarse_box,&coarse) && joint_usable(&coarse);
    int f=fpn_pick(roi,0,fine_floor,p->fine_box,&fine);
    int agree=c && f && joint_boxes_agree(&coarse,&fine);
    int coarse_margin=0,fine_margin=0;
    if (c) {
        unsigned side=coarse.width<coarse.height ? coarse.width : coarse.height;
        coarse_margin=coarse.score-p->coarse[side<16 ? 0 : side<32 ? 1 : 2];
        if (agree) coarse_margin+=p->coarse_agree;
        c=coarse_margin>=0;
    }
    if (f) {
        fine_margin=fine.score-p->fine[fine.width>=32 && fine.height>=32];
        f=fine_margin>=0 && (!c || fine_margin>coarse_margin+p->margin);
    }
    if (f) *box=fine;
    else if (c) *box=coarse;
    return c || f;
}

static unsigned joint_select(const struct face_hit *head,const struct face_hit *face,struct face_hit *box)
{
    if (head && joint_usable(head)) {
        *box=*head;
        return PORTRAIT_HEAD;
    }
    if (face && joint_usable(face)) {
        *box=*face;
        return face->score>=64 ? PORTRAIT_FACE : PORTRAIT_FACE_CHECK;
    }
    return 0;
}

static unsigned joint_detect(const unsigned char *pixels,const struct z72_subject_af_roi *roi,
                             struct face_hit *box,unsigned dim)
{
    if (!joint_encode(pixels)) return 0;
    struct face_hit head,face;
    int h=joint_pick_head(roi,dim,&head);
    int f=joint_pick(roi,5,face_gates,fine_face,&face);
    return joint_select(h ? &head : 0,f ? &face : 0,box);
}
#endif
