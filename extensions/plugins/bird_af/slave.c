/* SPDX-License-Identifier: MIT */
#include "subject_af_peer.h"

#ifdef Z72_BIRD_S4
#include "bird_joint_live.h"
#include "subject_af_slave_task.h"
typedef uint32_t u32;
#define NATIVE(a,r,...) ((r (*)(__VA_ARGS__))(a))
#define LOAD(a) __atomic_load_n(&(a),__ATOMIC_ACQUIRE)
#define STORE(a,b) __atomic_store_n(&(a),b,__ATOMIC_RELEASE)
#include "bird_fixed_parallel.h"
#include "confirmed_motion.h"

static void bird_start_helper(void)
{
    static const struct z72_af_slave_task task=Z72_AF_SLAVE_TASK(bird_assist_worker,1);
    static int attempted;
    if (attempted) return;
    attempted=1;
    bird_assist_id=NATIVE(0x1003bc3cu,int,const void *)(&task);
    if (bird_assist_id>0 && NATIVE(0x1003c2f0u,int,int,u32)(bird_assist_id,0)>=0)
        STORE(bird_assist_enabled,1);
}
#else
#define BIRD_CASCADE_TRIAL
#include "bird_cascade_live.h"
static int bird_fixed_parallel(const int16_t *src,int16_t *dst,unsigned width,unsigned height,
                               const struct bird_fixed_layer *layer,int relu)
{
    (void)src; (void)dst; (void)width; (void)height; (void)layer; (void)relu;
    return 0;
}
#endif

int z72_bird_af_infer(const unsigned char *frame,const struct z72_subject_af_roi *roi,
                      struct z72_subject_af_hit *hit)
{
#ifdef Z72_BIRD_S4
    bird_start_helper();
    if (!bird_work_begin()) return 0;
    struct bird_joint_result result=bird_joint_locate(frame,roi);
    if (bird_layer_aborted) return 0;
    const struct z72_subject_af_peer_request *request=z72_subject_af_request();
    int rank=bird_joint_box(&result,roi,hit);
    int found=bird_confirmed_motion(&result,frame,roi,request->epoch,request->source_tick,request->sequence,rank,hit);
    bird_work.target=found;
    z72_subject_af_report_work(&bird_work);
    return found!=0;
#else
    return bird_cascade_detect(frame,roi,0,0,hit);
#endif
}
