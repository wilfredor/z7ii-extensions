/* SPDX-License-Identifier: MIT */
#include "subject_af_peer.h"
#include "host_version.h"
#include "slave_peer.h"
#include "subject_af.h"

typedef z72_u32 u32;
#define CALL(a,r,...) ((r (*)(__VA_ARGS__))(a))

/* The subject worker accepts snapshots up to 125 ms old and its tracking
 * handoff rejects results older than 650 ms. Leave room for that handoff. */
enum { PEER_WAIT_MS=500, PEER_POLL_MS=5, PEER_WAKE_ATTEMPTS=3 };
enum peer_result { PEER_LOCAL,PEER_MISS,PEER_HIT,PEER_TIMEOUT,PEER_CANCELLED };
static struct z72_subject_af_mailbox *mailbox;
static int host_r5,peer_wake_supported;
static u32 sequence,peer_version,bird_peer_ready,peer_busy;

#include "subject_af_peer_timing.h"

static struct af_perf pet_perf;
static u32 pet_peer_skipped;

#ifdef Z72_BIRD_S4
/* Written and read on the main AF worker, only for completed bird replies. */
static struct z72_subject_af_work bird_work;
const struct z72_subject_af_work *z72_subject_af_bird_work(void) { return &bird_work; }
/* Only the portrait worker submits people requests and consumes this snapshot. */
static struct z72_subject_af_work people_work;
const struct z72_subject_af_work *z72_subject_af_people_work(void) { return &people_work; }
#endif

int z72_subject_af_bird_peer_ready(void)
{
    return __atomic_load_n(&bird_peer_ready,__ATOMIC_ACQUIRE);
}

static struct z72_subject_af_mailbox *connect_peer(void)
{
    if (!host_r5) host_r5=z72_host_detect()==Z72_HOST_R5 ? 1 : -1;
    if (host_r5!=1) return 0;
    const volatile struct z72_slave_peer_header *header=z72_slave_peer_image();
    if (!header) return 0;
    z72_slave_peer_invalidate(header,sizeof(*header));
    u32 version=header->version;
    if (header->protocol!=Z72_SUBJECT_AF_PEER_PROTOCOL ||
        version<Z72_SUBJECT_AF_PEER_BIRD_V1 || version>Z72_SUBJECT_AF_PEER_VERSION ||
        header->bytes!=sizeof(struct z72_subject_af_mailbox)) return 0;
    struct z72_subject_af_mailbox *candidate=z72_slave_peer_alias((u32)header->mailbox,sizeof(*candidate));
    u32 offset=(u32)candidate-(u32)header;
    if (!candidate || offset<64u || offset>Z72_SLAVE_MAX_IMAGE-sizeof(*candidate)) return 0;
    peer_version=version;
    peer_wake_supported=z72_slave_peer_wake_supported(header);
    __atomic_store_n(&bird_peer_ready,1,__ATOMIC_RELEASE);
    return candidate;
}

static enum peer_result peer_detect(enum z72_subject_af_model model,const unsigned char *frame,
                                   const struct z72_subject_af_roi *roi,u32 epoch,u32 source_tick,int (*current)(u32),
                                   struct z72_subject_af_hit *hit,struct af_peer_sample *sample)
{
    if (!mailbox) mailbox=connect_peer();
    if (!mailbox || (peer_version==Z72_SUBJECT_AF_PEER_BIRD_V1 && model!=Z72_SUBJECT_AF_BIRD) ||
        (peer_version<Z72_SUBJECT_AF_PEER_PEOPLE_V3 && model==Z72_SUBJECT_AF_PEOPLE) ||
        (peer_version<Z72_SUBJECT_AF_PEER_PET_V4 && model==Z72_SUBJECT_AF_PET))
        return PEER_LOCAL;

    volatile struct z72_subject_af_peer_reply *reply=&mailbox->reply;
    z72_slave_peer_invalidate(reply,sizeof(*reply));
    /* A timed-out or cancelled request can still own the remote pixels. */
    if (reply->sequence!=sequence) {
        if (peer_wake_supported) z72_slave_peer_notify();
#ifdef Z72_BIRD_S4
        /* Don't run a second full-frame network on the GUI SoC while the
         * peer is still busy with a previous request. */
        if (model==Z72_SUBJECT_AF_BIRD || model==Z72_SUBJECT_AF_PEOPLE) return PEER_CANCELLED;
#endif
        return PEER_LOCAL;
    }
    if (!++sequence) ++sequence;
    u32 start=z72_subject_af_tick();
    u32 perf_start=sample ? af_perf_us() : 0;
    CALL(0x10360f44u,void,void *,const void *,u32)(mailbox->pixels,frame,sizeof(mailbox->pixels));
    z72_slave_peer_clean(mailbox->pixels,sizeof(mailbox->pixels));
    mailbox->request.roi=*roi;
    mailbox->request.model=model;
    mailbox->request.epoch=epoch;
    mailbox->request.source_tick=source_tick;
    __asm__ volatile("dmb sy" ::: "memory");
    mailbox->request.sequence=sequence;
    z72_slave_peer_clean(&mailbox->request,sizeof(mailbox->request));

    unsigned wake_attempts=peer_wake_supported ? PEER_WAKE_ATTEMPTS : 0;
    for (;;) {
        z72_slave_peer_invalidate(reply,sizeof(*reply));
        if (!current(epoch)) return PEER_CANCELLED;
        if (z72_subject_af_tick()-start>=PEER_WAIT_MS) return PEER_TIMEOUT;
        if (reply->sequence==sequence) {
            __asm__ volatile("dmb sy" ::: "memory");
            if (sample) {
                sample->roundtrip_us=af_perf_us()-perf_start;
                sample->slave_report=reply->inference_tag==Z72_SUBJECT_AF_TIMING_TAG;
                if (sample->slave_report) sample->slave_ticks=reply->inference_ticks;
            }
#ifdef Z72_BIRD_S4
            if (model==Z72_SUBJECT_AF_BIRD) bird_work=reply->work;
            if (model==Z72_SUBJECT_AF_PEOPLE) people_work=reply->work;
#endif
            if (!reply->found) return PEER_MISS;
            *hit=reply->hit;
            return PEER_HIT;
        }
        if (wake_attempts) {
            --wake_attempts;
            if (z72_slave_peer_notify()) wake_attempts=0;
        }
        CALL(0x103dc539u,void,u32)(PEER_POLL_MS);
    }
}

static enum peer_result try_peer(enum z72_subject_af_model model,const unsigned char *frame,
                                 const struct z72_subject_af_roi *roi,u32 epoch,u32 source_tick,int (*current)(u32),
                                 struct z72_subject_af_hit *hit,struct af_peer_sample *sample)
{
#ifdef Z72_BIRD_S4
    if (model==Z72_SUBJECT_AF_PEOPLE) people_work.tag=0;
#endif
    if (!current(epoch)) return PEER_CANCELLED;
    if (__atomic_exchange_n(&peer_busy,1,__ATOMIC_ACQUIRE)) return PEER_LOCAL;
    enum peer_result result=peer_detect(model,frame,roi,epoch,source_tick,current,hit,sample);
    __atomic_store_n(&peer_busy,0,__ATOMIC_RELEASE);
    return result;
}

int z72_subject_af_peer_infer_with_data(enum z72_subject_af_model model,const unsigned char *frame,
                                      const struct z72_subject_af_roi *roi,u32 epoch,u32 request_data,
                                      int (*current)(u32),struct z72_subject_af_hit *hit)
{
    enum peer_result result=try_peer(model,frame,roi,epoch,request_data,current,hit,0);
    return result==PEER_LOCAL ? -1 : result==PEER_HIT;
}

int z72_pet_af_peer_infer(const unsigned char *frame,const struct z72_subject_af_roi *roi,
                         u32 epoch,int (*current)(u32),struct z72_subject_af_hit *hit)
{
    struct af_peer_sample sample={0};
    enum peer_result result=try_peer(Z72_SUBJECT_AF_PET,frame,roi,epoch,0,current,hit,&sample);
    if (result==PEER_LOCAL) {
        __atomic_add_fetch(&pet_peer_skipped,1u,__ATOMIC_RELAXED);
        return -1;
    }
    af_record_perf(&pet_perf,result,0,&sample,result==PEER_HIT);
    return result==PEER_HIT ? 1 : result==PEER_MISS ? 0 : -1;
}

void z72_pet_af_peer_timing(struct z72_diagnostic_log *log)
{
    af_collect_perf(log,&pet_perf);
    z72_diagnostics_u32(log,"peer_skipped",__atomic_load_n(&pet_peer_skipped,__ATOMIC_RELAXED));
}

int z72_subject_af_run_detector(const struct z72_subject_af_detector *detector,const unsigned char *frame,
                                const struct z72_subject_af_roi *roi,u32 epoch,u32 source_tick,
                                struct z72_subject_af_hit *hit)
{
    enum z72_subject_af_model model=detector->peer_model;
#ifdef Z72_BIRD_S4
    u32 start=detector->timing ? z72_subject_af_tick() : 0;
#endif
    struct af_perf *perf=model==Z72_SUBJECT_AF_AIRCRAFT ? &aircraft_perf :
                         model==Z72_SUBJECT_AF_VEHICLE ? &vehicle_perf : 0;
    struct af_peer_sample sample={0};
    enum peer_result peer=model ? try_peer(model,frame,roi,epoch,source_tick,z72_subject_af_current,hit,
                                           perf ? &sample : 0) : PEER_LOCAL;
    if (peer==PEER_CANCELLED) {
        if (perf) af_record_perf(perf,peer,0,&sample,0);
        return 0;
    }
    u32 local_start=perf && peer==PEER_LOCAL ? af_perf_us() : 0;
    int result=peer==PEER_LOCAL ? detector->detect(frame,roi,epoch,hit) : peer==PEER_HIT;
    if (perf) {
        u32 local_us=peer==PEER_LOCAL ? af_perf_us()-local_start : 0;
        af_record_perf(perf,peer,local_us,&sample,result>0);
    }
#ifdef Z72_BIRD_S4
    if (model==Z72_SUBJECT_AF_BIRD && peer==PEER_LOCAL) {
        bird_work=(struct z72_subject_af_work){.target=result};
        result=result!=0;
    }
#endif
#ifdef Z72_BIRD_S4
    u32 detect_ms=detector->timing ? z72_subject_af_tick()-start : 0;
#endif
    if (result>0 && detector->refine) {
        if (!z72_subject_af_current(epoch)) return 0;
        detector->refine(frame,roi,hit);
        if (!z72_subject_af_current(epoch)) return 0;
    }
#ifdef Z72_BIRD_S4
    if (detector->timing)
        detector->timing(detect_ms,z72_subject_af_tick()-start,peer==PEER_LOCAL,peer==PEER_TIMEOUT,result>0);
#endif
    return result;
}
