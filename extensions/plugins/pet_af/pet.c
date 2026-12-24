/* SPDX-License-Identifier: MIT */
#include "pet.h"
#include "subject_af_face.h"
#include "subject_af_match.h"
#include "diagnostics.h"

typedef z72_u32 u32;
#define CALL(a,r,...) ((r (*)(__VA_ARGS__))(a))
#define WORD(a) (*(volatile u32 *)(a))
#define LOAD(a) __atomic_load_n(&(a),__ATOMIC_ACQUIRE)
#define STORE(a,v) __atomic_store_n(&(a),(v),__ATOMIC_RELEASE)
#define INC(a) __atomic_add_fetch(&(a),1u,__ATOMIC_RELAXED)

enum { IDLE, FILLING, READY, BUSY };
enum { INTERVAL_MS=65u, MAX_AGE_MS=180u };
struct pet_sample {
    struct z72_subject_af_roi roi;
    u32 epoch,native_generation,focus,area,tick;
};
struct pet_result {
    struct pet_sample sample;
    struct z72_subject_af_box box;
    struct subject_patch patch;
    int valid,confirmed;
};

/* The recognition task provides one bounded snapshot. Inference runs off-task. */
static _Alignas(64) unsigned char pixels[Z72_SUBJECT_AF_WIDTH*Z72_SUBJECT_AF_HEIGHT];
static struct pet_sample snapshot;
static struct pet_result recent;
static struct z72_subject_af_task task;
static u32 snapshot_state,result_lock,native_generation,last_tick,last_epoch;
static u32 jobs_200,jobs_203,jobs_204,jobs_206,invalid_frame,native_faces,applied,confirmed;
static u32 valid_heads;

static int same_view(const struct pet_sample *a,const struct pet_sample *b)
{
    return a->epoch==b->epoch && a->native_generation==b->native_generation &&
        a->focus==b->focus && a->area==b->area &&
        a->roi.left==b->roi.left && a->roi.top==b->roi.top &&
        a->roi.right==b->roi.right && a->roi.bottom==b->roi.bottom;
}

static int current(const struct pet_sample *sample)
{
    u32 focus=CALL(0x1063c7d5u,u32,u32)(Z72_SUBJECT_AF_FOCUS);
    return sample->epoch==pet_af_enabled_epoch() && sample->native_generation==LOAD(native_generation) &&
        sample->focus==focus && z72_face_area(focus,Z72_FACE_ANIMALS)==sample->area &&
        z72_subject_af_tick()-sample->tick<=MAX_AGE_MS;
}

static int fits(unsigned x,unsigned y,const struct z72_subject_af_box *box)
{
    return box->width>=16u && box->height>=16u &&
        x>=box->width/2u && x+box->width/2u<Z72_SUBJECT_AF_WIDTH &&
        y>=box->height/2u && y+box->height/2u<Z72_SUBJECT_AF_HEIGHT;
}

static int nearby(const struct z72_subject_af_box *a,const struct z72_subject_af_box *b)
{
    return subject_patch_abs((int)a->x-(int)b->x)<=(int)(b->width/3u) &&
        subject_patch_abs((int)a->y-(int)b->y)<=(int)(b->height/3u) &&
        a->width<=2*b->width && b->width<=2*a->width &&
        a->height<=2*b->height && b->height<=2*a->height;
}

static int snapshot_current(u32 epoch)
{
    return snapshot.epoch==epoch && current(&snapshot);
}

static int infer(struct pet_result *next)
{
    struct z72_subject_af_hit hit;
    int found=z72_pet_af_peer_infer(pixels,&next->sample.roi,next->sample.epoch,snapshot_current,&hit);
    if (found<=0) return found==0;
    next->box=(struct z72_subject_af_box){
        (hit.x*Z72_SUBJECT_AF_WIDTH)>>16,(hit.y*Z72_SUBJECT_AF_HEIGHT)>>16,
        (hit.width*Z72_SUBJECT_AF_WIDTH)>>16,(hit.height*Z72_SUBJECT_AF_HEIGHT)>>16
    };
    const struct z72_subject_af_box *box=&next->box;
    if (!fits(box->x,box->y,box)) return 1;
    unsigned short_side=box->width<box->height ? box->width : box->height;
    next->patch.x=box->x;
    next->patch.y=box->y;
    next->patch.side=short_side>40u ? 40u : short_side;
    next->valid=subject_patch_sample(pixels,box->x,box->y,next->patch.side,next->patch.pixels);
    if (next->valid) INC(valid_heads);
    return 1;
}

static void worker(void *unused)
{
    (void)unused;
    for (;;) {
        u32 state=READY;
        if (__atomic_compare_exchange_n(&snapshot_state,&state,BUSY,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) {
            struct pet_result next={.sample=snapshot};
            if (infer(&next) && current(&next.sample) && !__atomic_exchange_n(&result_lock,1u,__ATOMIC_ACQUIRE)) {
                next.confirmed=next.valid && recent.valid && same_view(&recent.sample,&next.sample) &&
                    next.sample.tick-recent.sample.tick<=MAX_AGE_MS && nearby(&recent.box,&next.box);
                if (next.confirmed) INC(confirmed);
                recent=next;
                STORE(result_lock,0);
            }
            STORE(snapshot_state,IDLE);
        }
        CALL(0x103dc539u,void,u32)(pet_af_enabled_epoch() ? 5u : 60u);
    }
}

static void capture(const unsigned char *image,const struct pet_sample *sample)
{
    if (last_epoch==sample->epoch && sample->tick-last_tick<INTERVAL_MS) return;
    u32 state=IDLE;
    if (!__atomic_compare_exchange_n(&snapshot_state,&state,FILLING,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) return;
    last_epoch=sample->epoch;
    last_tick=sample->tick;
    snapshot=*sample;
    CALL(0x10360f44u,void,void *,const void *,u32)(pixels,image,sizeof(pixels));
    STORE(snapshot_state,READY);
}

static void supplement(u32 job,u32 focus,u32 area)
{
    u32 epoch=pet_af_enabled_epoch();
    if (!epoch) return;
    switch (*(const volatile uint16_t *)(WORD(job+0x0cu)+4u)) {
    case 0x200u: INC(jobs_200); break;
    case 0x203u: INC(jobs_203); break;
    case 0x204u: INC(jobs_204); break;
    case 0x206u: INC(jobs_206); break;
    default: return;
    }
    struct pet_sample sample={.epoch=epoch,.focus=focus,.area=area,.tick=z72_subject_af_tick()};
    const unsigned char *image=z72_face_input(job,area,&sample.roi);
    if (!image) {
        INC(invalid_frame);
        return;
    }
    if (WORD(job+Z72_FACE_COUNT)) {
        INC(native_faces);
        INC(native_generation);
        return;
    }
    sample.native_generation=LOAD(native_generation);
    if (!__atomic_exchange_n(&result_lock,1u,__ATOMIC_ACQUIRE)) {
        struct subject_patch_match match;
        const struct z72_subject_af_box *box=&recent.box;
        if (recent.confirmed && same_view(&recent.sample,&sample) && sample.tick-recent.sample.tick<=MAX_AGE_MS &&
            subject_patch_track(image,&recent.patch,0,0,0,8,&match) &&
            z72_subject_af_contains(&sample.roi,match.x,match.y) && fits(match.x,match.y,box) && current(&sample)) {
            z72_face_write(job,match.x,match.y,box->width,box->height);
            WORD(job+Z72_FACE_COUNT)=1;
            INC(applied);
        }
        STORE(result_lock,0);
    }
    capture(image,&sample);
}

int pet_af_ready(void) { return z72_face_stage_ready(Z72_FACE_ANIMALS); }

void pet_af_install(void)
{
    if (z72_subject_af_start_task(&task,2u,worker)) z72_face_stage_register(Z72_FACE_ANIMALS,supplement);
}

static void collect(struct z72_diagnostic_log *log)
{
    z72_diagnostics_text(log,"model","pr28_baseline_head_q9");
    z72_diagnostics_u32(log,"enabled",!!pet_af_enabled_epoch());
    z72_diagnostics_u32(log,"worker",LOAD(task.started));
    z72_diagnostics_u32(log,"jobs_200",LOAD(jobs_200));
    z72_diagnostics_u32(log,"jobs_203",LOAD(jobs_203));
    z72_diagnostics_u32(log,"jobs_204",LOAD(jobs_204));
    z72_diagnostics_u32(log,"jobs_206",LOAD(jobs_206));
    z72_diagnostics_u32(log,"invalid_frame",LOAD(invalid_frame));
    z72_diagnostics_u32(log,"native_faces",LOAD(native_faces));
    z72_diagnostics_u32(log,"valid_heads",LOAD(valid_heads));
    z72_diagnostics_u32(log,"confirmed",LOAD(confirmed));
    z72_diagnostics_u32(log,"applied",LOAD(applied));
    z72_pet_af_peer_timing(log);
}

const struct z72_diagnostics_source pet_af_diagnostics={"pet_af",collect};
