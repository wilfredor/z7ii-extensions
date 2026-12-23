/* SPDX-License-Identifier: MIT */
#include "focus_assist.h"
#include "live_frame.h"
#include "display_state.h"
#include "photo_capture_state.h"

typedef z72_u32 u32;
#define WORD Z72_DISPLAY_WORD
#define BYTE Z72_DISPLAY_BYTE
#define HALF(a) (*(const volatile unsigned short *)(a))
#define CALL(a,r,...) ((r (*)(__VA_ARGS__))(a))

enum {
    LCD_WIDTH=1024, LCD_HEIGHT=682, GUIDE_LEFT=488, GUIDE_RIGHT=536,
    GUIDE_TOP=317, GUIDE_BOTTOM=365, BAR_WIDTH=136, BAR_HEIGHT=10,
    BAR_LEFT=291, BAR_RIGHT=BAR_LEFT+BAR_WIDTH+2, BAR_TOP=64, BAR_BOTTOM=BAR_TOP+BAR_HEIGHT+2,
    ARROW_MARGIN=24, METER_GUIDE=1u<<8, METER_DIRECTION_SHIFT=9,
    CENTER_TOLERANCE=24,
    DISPLAY_ROOT=0xb1d697dcu, LCD_ROOT=0xb202ce28u, LIVE_POOL=0xb202ce20u,
    FIRST_SLOT=1183, OBJECT_ID=0x2f33, SAMPLE_MS=64, STALE_MS=300
};
enum { HUD_BAR, HUD_GUIDE, HUD_COUNT };

struct box { u32 left, top, right, bottom; };
struct view {
    const unsigned char *y;
    u32 pitch, width, height, left, top;
    struct box viewport;
};

/* The preview consumer is the sole writer. The GUI reads a coherent snapshot. */
static u32 publication, published_session, published_time, published_meter;
static u32 last_session,last_sample,smooth,peak;
static struct box last_area;
/* Settings and the lens property are updated on the GUI task. The preview
 * and AF workers use the published session to discard samples from before
 * a setting or lens change. */
static u32 enabled=1,active_session,generation;
static u32 lens_type,last_lens_poll;
static int lens_checked;
static enum z72_inline_result frame_hook,phase_hook;
static u32 objects[HUD_COUNT],gui_depth,original_tick,last_repaint;

int mf_assist_enabled(void) { return enabled!=0; }

void mf_assist_set_enabled(u32 value)
{
    if (value==enabled) return;
    enabled=value;
    lens_checked=0;
    __atomic_store_n(&active_session,0,__ATOMIC_RELEASE);
}

u32 mf_session(void) { return __atomic_load_n(&active_session,__ATOMIC_ACQUIRE); }

static u32 now(void) { return CALL(0x1062e59du,u32,void)(); }

static int ram(u32 addr,u32 size)
{
    return !(addr&3u) && addr>=0xb1800000u && addr<=0xb5f00000u-size;
}

static int photo_lcd(void)
{
    u32 menu=BYTE(0xb1824f0cu),playback=BYTE(0xb1828174u),op=BYTE(0xb202be70u);
    return (op==0 || op==2 || op==5) && z72_active_photo_output()==Z72_LCD_OUTPUT &&
        (WORD(Z72_ACTIVE_OUTPUT_BITS)&7u)==Z72_LCD_OUTPUT &&
        WORD(0xb202f728u)==0xb1821b1cu && !WORD(0xb181dabcu) && !BYTE(0xb1821b18u) &&
        !HALF(0xb202c016u) && !(menu>=1 && menu<=3) && !(playback>=1 && playback<=3) &&
        !z72_photo_powering_off();
}

/* Same descriptor pool, crop and CPU addresses as the screenshot module. */
static int describe_frame(u32 frame,struct view *view)
{
    if (frame<DISPLAY_ROOT+0xf8u || frame>=DISPLAY_ROOT+0x538u ||
        (frame-DISPLAY_ROOT-0xf8u)%0x88u || HALF(frame+4u)!=2) return 0;
    u32 type=WORD(frame);
    if (type>1) return 0;
    u32 y=WORD(frame+(type ? 0x18u : 0x20u)),pitch=HALF(frame+6u),rows=HALF(frame+0xcu);
    u32 width=HALF(frame+(type ? 0xeu : 0xau)),height=type ? HALF(frame+0x10u) : rows;
    u32 left=type ? HALF(frame+0x12u) : 0,top=type ? HALF(frame+0x14u) : 0;
    struct box viewport={HALF(frame+0x70u),HALF(frame+0x72u),HALF(frame+0x74u),HALF(frame+0x76u)};
    if (!pitch || pitch>4096 || !rows || rows>4096 || width<8 || height<8 ||
        left+width>pitch || top+height>rows || viewport.left>=viewport.right ||
        viewport.top>=viewport.bottom || viewport.right>8192 || viewport.bottom>8192 ||
        y<0x40000000u || y>0xffffffffu-pitch*rows) return 0;
    for (u32 page=y>>20;page<=(y+pitch*rows-1u)>>20;++page) {
        u32 entry=WORD(0xb2b74000u+4u*page)^(page<<20);
        if (entry!=0x14422u && entry!=0x14426u) return 0;
    }
    *view=(struct view){(const unsigned char *)y,pitch,width,height,left,top,viewport};
    return 1;
}

/* The LCD rectangle layer is independent of the preview pixels. Its single
 * enabled rectangle identifies the visible point, including off-center points. */
static int focus_area(struct box *box,u32 *guide)
{
    u32 driver=WORD(0xb180856cu);
    if ((driver!=0xb1801250u && driver!=0xb180126cu) || BYTE(0xb180854cu)) return 0;
    u32 offset=WORD(driver+4u);
    if (offset!=(driver==0xb180126cu ? 0x4000u : 0)) return 0;
    u32 bank=0x20140000u+offset;
    u32 low=WORD(bank+0x1c00u),high=WORD(bank+0x1c04u)&0x3ffu;
    if ((low&(low-1u)) || (high&(high-1u)) || (low && high)) return 0;
    *guide=!(low|high);
    if (*guide) {
        if (low!=WORD(bank+0x1c00u) || high!=(WORD(bank+0x1c04u)&0x3ffu)) return 0;
        *box=(struct box){GUIDE_LEFT,GUIDE_TOP,GUIDE_RIGHT,GUIDE_BOTTOM};
        return 1;
    }
    u32 slot=low ? (u32)__builtin_ctz(low) : 32u+(u32)__builtin_ctz(high);
    u32 reg=bank+4u*slot;
    u32 pos=WORD(reg+0x1800u),size=WORD(reg+0x1900u),lines=WORD(reg+0x1a00u);
    if (low!=WORD(bank+0x1c00u) || high!=(WORD(bank+0x1c04u)&0x3ffu) ||
        pos!=WORD(reg+0x1800u) || size!=WORD(reg+0x1900u) || lines!=WORD(reg+0x1a00u)) return 0;
    u32 x=pos&0xffffu,y=(pos>>16)&0x3fffu,w=size&0xffffu,h=(size>>16)&0x3fffu;
    u32 inset_x=((lines>>16)&63u)+1u,inset_y=(lines&63u)+1u;
    if (w<=2u*inset_x || h<=2u*inset_y || x+w>LCD_WIDTH || y+h>LCD_HEIGHT) return 0;
    *box=(struct box){x+inset_x,y+inset_y,x+w-inset_x,y+h-inset_y};
    return 1;
}

static unsigned magnitude(int value) { return value<0 ? -value : value; }

static __attribute__((target("hwdiv"))) int measure(const struct view *view,const struct box *box,u32 *score)
{
    /* Normalize the hardware point from panel space into the same viewport
     * used to place this source. Only sample the interior of the mapped box. */
    const struct box *vp=&view->viewport;
    u32 left=box->left*vp->right/LCD_WIDTH,right=box->right*vp->right/LCD_WIDTH;
    u32 top=box->top*vp->bottom/LCD_HEIGHT,bottom=box->bottom*vp->bottom/LCD_HEIGHT;
    if (left<vp->left || top<vp->top || left>=right || top>=bottom) return 0;
    u32 dx=vp->right-vp->left,dy=vp->bottom-vp->top;
    left=view->left+((left-vp->left)*view->width+dx-1u)/dx;
    right=view->left+(right-vp->left)*view->width/dx;
    top=view->top+((top-vp->top)*view->height+dy-1u)/dy;
    bottom=view->top+(bottom-vp->top)*view->height/dy;
    if (right<=left+4u || bottom<=top+4u) return 0;

    /* Bounded spatial sampling. The two centered luma gradients use only
     * adjacent pixels and remain inside the box at every point. */
    u32 step_x=1u+(right-left-1u)/24u,step_y=1u+(bottom-top-1u)/24u;
    u32 sum=0,count=0;
    for (u32 y=top+1u;y+1u<bottom;y+=step_y) {
        const unsigned char *above=view->y+(y-1u)*view->pitch;
        const unsigned char *row=above+view->pitch,*below=row+view->pitch;
        for (u32 x=left+1u;x+1u<right;x+=step_x) {
            unsigned gx=magnitude((int)row[x+1u]-row[x-1u]);
            unsigned gy=magnitude((int)below[x]-above[x]);
            sum+=gx*gx+gy*gy;
            ++count;
        }
    }
    *score=(sum*8u+count/2u)/count;
    return 1;
}

static void publish(u32 token,u32 time,u32 value)
{
    u32 n=__atomic_add_fetch(&publication,1,__ATOMIC_ACQ_REL);
    __atomic_store_n(&published_session,token,__ATOMIC_RELAXED);
    __atomic_store_n(&published_time,time,__ATOMIC_RELAXED);
    __atomic_store_n(&published_meter,value,__ATOMIC_RELAXED);
    __atomic_store_n(&publication,n+1u,__ATOMIC_RELEASE);
}

static __attribute__((target("hwdiv"))) void sample(u32 frame,u32 token)
{
    u32 time=now();
    if (token==last_session && time-last_sample<SAMPLE_MS) return;
    struct box area;
    struct view view;
    u32 guide,score;
    if (!describe_frame(frame,&view) || !focus_area(&area,&guide) ||
        !measure(&view,&area,&score) || mf_session()!=token) return;

    if (token!=last_session || area.left!=last_area.left ||
        area.top!=last_area.top || area.right!=last_area.right || area.bottom!=last_area.bottom) {
        smooth=peak=score;
    } else {
        /* Avoid blending across a gap, but keep the scale for this measurement box. */
        smooth=time-last_sample>STALE_MS ? score : (smooth+score+1u)/2u;
        if (smooth>peak) peak=smooth;
    }
    last_session=token;
    last_area=area;
    last_sample=time;
    u32 fill=peak ? (smooth*BAR_WIDTH+peak/2u)/peak : 0;
    /* Direction has been calibrated at the center. The bar can still follow
     * a native point elsewhere on the display. */
    int centered=magnitude((int)(area.left+area.right)-LCD_WIDTH)<=2u*CENTER_TOLERANCE &&
                 magnitude((int)(area.top+area.bottom)-LCD_HEIGHT)<=2u*CENTER_TOLERANCE;
    enum mf_direction direction=centered ? mf_phase_direction(token,time) : MF_DIRECTION_NONE;
    publish(token,time,fill|(guide ? METER_GUIDE : 0)|(direction<<METER_DIRECTION_SHIFT));
}

void mf_observe_frame(u32 route,u32 frame)
{
    u32 token=mf_session();
    if (token && route==0 && photo_lcd()) sample(frame,token);
}

static void rectangle(u32 *rect,u32 left_top,u32 right_bottom,u32 color)
{
    rect[4]=left_top;
    rect[5]=right_bottom;
    rect[14]=color;
    CALL(0x106eefb3u,void,u32 *)(rect);
}

static void paint_arrow(u32 *rect,enum mf_direction direction)
{
    const u32 ink=0xffd386ffu;
    int farther=direction==MF_DIRECTION_FARTHER;
    u32 left=farther ? BAR_RIGHT+4u : BAR_LEFT-ARROW_MARGIN;
    u32 tip=farther ? left+16u : left+4u;
    rectangle(rect,left|(BAR_TOP<<16),(left+20u)|(BAR_BOTTOM<<16),0x101010d8u);
    u32 shaft=farther ? left+4u : tip+6u;
    rectangle(rect,shaft|((BAR_TOP+5u)<<16),(shaft+7u)|((BAR_TOP+8u)<<16),ink);
    for (u32 row=0;row<=10u;++row) {
        u32 distance=magnitude((int)row-5),y=BAR_TOP+1u+row;
        u32 a=farther ? tip-5u : tip+distance;
        u32 b=farther ? tip+1u-distance : tip+6u;
        rectangle(rect,a|(y<<16),b|((y+1u)<<16),ink);
    }
}

static void paint_meter(u32 object)
{
    if (!WORD(object+0x44u)) return;
    u32 rect[24];
    for (u32 i=0;i<24;++i) rect[i]=WORD(object+4u*i);
    u32 tl=rect[4],br=rect[5],visible=rect[10];
    rect[10]=1;
    if (rect[0]==OBJECT_ID+HUD_BAR) {
        rectangle(rect,tl,br,0);
        if (!visible) return;
        rectangle(rect,BAR_LEFT|(BAR_TOP<<16),BAR_RIGHT|(BAR_BOTTOM<<16),0x101010d8u);
        u32 fill=rect[2]&255u;
        if (fill && fill<=BAR_WIDTH) rectangle(rect,(BAR_LEFT+1u)|((BAR_TOP+1u)<<16),
            (BAR_LEFT+1u+fill)|((BAR_BOTTOM-1u)<<16),0x54dedcffu);
        enum mf_direction direction=rect[2]>>8;
        if (direction!=MF_DIRECTION_NONE) paint_arrow(rect,direction);
    } else {
        const u32 color=visible ? 0x54dedcffu : 0;
        rectangle(rect,tl, (tl&0xffff0000u)+(br&0xffffu)+0x20000u,color);
        rectangle(rect,(br&0xffff0000u)-0x20000u+(tl&0xffffu),br,color);
        rectangle(rect,tl,(br&0xffff0000u)+(tl&0xffffu)+2u,color);
        rectangle(rect,(tl&0xffff0000u)+(br&0xffffu)-2u,br,color);
    }
}

static u32 update_object(u32 pool,u32 slots,u32 index,int visible,u32 value,int repaint)
{
    u32 slot=FIRST_SLOT+index,object=WORD(slots+4u*slot);
    if (object && (object!=objects[index] || !ram(object,0x140u) ||
                   WORD(object)!=OBJECT_ID+index || WORD(object+0x48u)!=LCD_ROOT ||
                   WORD(object+0x4cu)!=(u32)paint_meter)) return 0;
    if (!object && visible) {
        object=CALL(0x10634623u,u32,u32,u32,u32)(pool,0,slot);
        if (!object) return 0;
        objects[index]=object;
        WORD(object)=OBJECT_ID+index;
        *(volatile unsigned short *)(object+4u)=6;
        WORD(object+8u)=0;
        WORD(object+0xcu)=6;
        u32 tl=(BAR_LEFT-ARROW_MARGIN)|(BAR_TOP<<16),br=(BAR_RIGHT+ARROW_MARGIN)|(BAR_BOTTOM<<16);
        if (index==HUD_GUIDE) {
            tl=(GUIDE_LEFT*720u/LCD_WIDTH)|((GUIDE_TOP*480u/LCD_HEIGHT)<<16);
            br=((GUIDE_RIGHT*720u+LCD_WIDTH-1u)/LCD_WIDTH)|
                (((GUIDE_BOTTOM*480u+LCD_HEIGHT-1u)/LCD_HEIGHT)<<16);
        }
        WORD(object+0x98u)=WORD(object+0x10u)=tl;
        WORD(object+0x9cu)=WORD(object+0x14u)=br;
        WORD(object+0x28u)=0;
        WORD(object+0x2cu)=1;
        WORD(object+0x34u)=WORD(object+0x3cu)=2;
        WORD(object+0x38u)=WORD(object+0x40u)=0;
        WORD(object+0x48u)=LCD_ROOT;
        CALL(0x106ef00bu,void,u32,u32)(object,LCD_ROOT);
        CALL(0x10739a7du,void,u32,u32)(object,(u32)paint_meter);
        CALL(0x10635cebu,void,u32,u32)(LCD_ROOT,object);
    }
    if (!object) return 0;
    if (!!WORD(object+0x28u)!=!!visible) CALL(0x106361b7u,void,u32,u32)(object,visible);
    if (visible && (WORD(object+8u)!=value || repaint)) {
        WORD(object+8u)=value;
        CALL(0x1063618bu,void,u32,u32)(object,1);
        CALL(0x1063618bu,void,u32,u32)(LCD_ROOT,1);
    }
    return WORD(object+0x44u);
}

static void update_hud(int repaint)
{
    if ((WORD(Z72_ACTIVE_OUTPUT_BITS)&7u)!=Z72_LCD_OUTPUT || BYTE(0xb180854cu) ||
        z72_photo_powering_off() || z72_display_work_pending() || !CALL(0x1052336bu,u32,void)()) return;
    u32 pool=WORD(LIVE_POOL);
    if (!ram(pool,12) || HALF(pool+4u)<FIRST_SLOT+HUD_COUNT) return;
    u32 slots=WORD(pool+8u);
    if (!ram(slots,4u*(FIRST_SLOT+HUD_COUNT))) return;

    u32 active=mf_session();
    int live=photo_lcd(),visible=active && live;
    u32 clock=now();
    repaint=repaint && clock-last_repaint>=SAMPLE_MS;
    if (repaint) last_repaint=clock;
    u32 value=0;
    if (visible) {
        u32 n=__atomic_load_n(&publication,__ATOMIC_ACQUIRE);
        u32 token=__atomic_load_n(&published_session,__ATOMIC_RELAXED);
        u32 time=__atomic_load_n(&published_time,__ATOMIC_RELAXED);
        u32 data=__atomic_load_n(&published_meter,__ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (!(n&1u) && n==__atomic_load_n(&publication,__ATOMIC_RELAXED) &&
            token==active && token==mf_session() && (int)(clock-time)<=(int)STALE_MS) value=data;
    }
    u32 direction=value>>METER_DIRECTION_SHIFT;
    if (direction!=MF_DIRECTION_NONE && direction!=mf_phase_direction(active,clock)) direction=MF_DIRECTION_NONE;
    u32 dirty=update_object(pool,slots,HUD_BAR,visible,(value&255u)|(direction<<8),repaint);
    dirty|=update_object(pool,slots,HUD_GUIDE,visible && (value&METER_GUIDE),0,repaint);
    if (dirty && live && !z72_display_work_pending() && CALL(0x1052273fu,u32,void)() &&
        !z72_display_work_pending() && (WORD(Z72_ACTIVE_OUTPUT_BITS)&7u)==Z72_LCD_OUTPUT)
        CALL(0x105218bbu,void,void)();
}

/* The same cadence also bounds retries if another feature is installing a hook. */
static void update_session(void)
{
    if (!enabled || !photo_lcd()) return;
    u32 time=now();
    if (lens_checked && time-last_lens_poll<SAMPLE_MS) return;
    last_lens_poll=time;
    u32 type=CALL(0x10634177u,u32,u32)(0x2014u);
    if (!lens_checked || type!=lens_type) {
        lens_type=type;
        lens_checked=1;
        __atomic_store_n(&active_session,0,__ATOMIC_RELEASE);
    }
    if (type!=0 && type!=2) return;
    if (frame_hook==Z72_INLINE_BUSY) frame_hook=z72_live_frame_install();
    if (frame_hook!=Z72_INLINE_READY) return;
    if (phase_hook==Z72_INLINE_BUSY) phase_hook=mf_phase_install();
    if (!mf_session()) {
        if (++generation==0) ++generation;
        __atomic_store_n(&active_session,generation,__ATOMIC_RELEASE);
    }
}

void mf_before_live(void)
{
    if (gui_depth++==0) original_tick=WORD(0xb181dd90u);
}

void mf_after_live(void)
{
    if (gui_depth==1) {
        update_session();
        if (mf_session() || objects[HUD_BAR] || objects[HUD_GUIDE])
            update_hud(original_tick!=WORD(0xb181dd90u));
    }
    --gui_depth;
}
