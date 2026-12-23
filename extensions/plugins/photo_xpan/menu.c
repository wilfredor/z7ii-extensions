/* SPDX-License-Identifier: MIT */
#include "menu_font.h"
#include "menu_fallback_glyphs.h"
#include "setup_switch.h"
#include "value_images.h"
#include "xpan.h"

typedef z72_u32 u32;
enum { FIRST_OPTION_LABEL=1, LABEL_COUNT=FIRST_OPTION_LABEL+Z72_VIEW_COUNT };
enum { FIRST_ROW=0x36b0u, CHOICE_LAYOUT=0x1187c570u };
static const unsigned char options[Z72_VIEW_COUNT]={
    Z72_VIEW_ORIGINAL,Z72_VIEW_SQUARE,Z72_VIEW_5_4,Z72_VIEW_4_3,
    Z72_VIEW_16_9,Z72_VIEW_2_1,Z72_VIEW_239_100,Z72_VIEW_XPAN
};
static struct {
    u32 header[6],title[24],rows[Z72_VIEW_COUNT][7],maps[Z72_VIEW_COUNT];
    u32 events[ROTATION_EVENTS][4],callbacks[5];
} choice;
static z72_open_setup_choice open_choice;

static const unsigned short *label(u32 language,u32 offset)
{
    static const unsigned short *const titles[]={u"Viewfinder area",u"取景区域",u"取景區域"};
    static const unsigned short *const original[]={u"Original",u"原厂",u"原廠"};
    static const unsigned short *const names[Z72_VIEW_COUNT]={
        [Z72_VIEW_XPAN]=u"65:24 XPAN", [Z72_VIEW_SQUARE]=u"1:1", [Z72_VIEW_5_4]=u"5:4",
        [Z72_VIEW_4_3]=u"4:3", [Z72_VIEW_16_9]=u"16:9", [Z72_VIEW_2_1]=u"2:1",
        [Z72_VIEW_239_100]=u"2.39:1"
    };
    if (!offset) return titles[language];
    const u32 area=options[offset-FIRST_OPTION_LABEL];
    return area==Z72_VIEW_ORIGINAL ? original[language] : names[area];
}

static u32 status(void) { return Z72_VALUE_NONE; }

static void init(const u32 *page)
{
    const u32 area=z72_xpan_area();
    u32 row=0;
    while (row+1u<Z72_VIEW_COUNT && options[row]!=area) ++row;
    setup_switch_page_init(page,choice.title[0],FIRST_ROW+row);
}

static u32 open(u32 a,u32 b,u32 c,u32 d)
{
    (void)a;(void)b;(void)c;(void)d;
    return open_choice(choice.header,choice.callbacks);
}

static u32 pick(u32 a,u32 b,u32 c,u32 d)
{
    (void)a;(void)b;(void)c;(void)d;
    const u32 page=Z72_SWITCH_CALL(0x1063c2b3u,u32,void)();
    if (page!=ROTATION_PAGE || Z72_SWITCH_WORD(page+0x28)!=(u32)choice.header) return 1;
    const volatile unsigned short *cursor=(const volatile unsigned short *)(page+0x16);
    const u32 row=cursor[0]+cursor[1];
    if (row>=Z72_VIEW_COUNT || !z72_xpan_save(options[row])) return 1;
    Z72_SWITCH_CALL(0x1063837du,void,u32)(0x431u);
    return 0;
}

static struct z72_menu_page bind_page(u32 text,z72_open_setup_choice opener)
{
    const u32 *stock=(const u32 *)0xb18545fcu;
    const u32 *events=(const u32 *)Z72_SWITCH_WORD(stock[4]);
    void (*copy)(void *,const void *,u32)=Z72_SWITCH_CALL(0x10360facu,void,void *,const void *,u32);
    open_choice=opener;
    copy(choice.header,stock,sizeof(choice.header));
    copy(choice.title,(const void *)stock[2],sizeof(choice.title));
    copy(choice.callbacks,(const void *)0x10969c14u,sizeof(choice.callbacks));
    copy(choice.events,events,sizeof(choice.events));
    choice.title[0]=text;
    choice.title[1]=1;
    choice.header[1]=CHOICE_LAYOUT;
    choice.header[2]=(u32)choice.title;
    choice.header[3]=(u32)choice.rows;
    choice.header[4]=(u32)choice.maps;
    choice.header[5]=(Z72_VIEW_COUNT<<16)|Z72_VIEW_COUNT;
    choice.callbacks[0]=(u32)init;
    for (u32 row=0;row<Z72_VIEW_COUNT;++row) {
        u32 *item=choice.rows[row];
        copy(item,(const void *)stock[3],sizeof(choice.rows[row]));
        item[0]=text+FIRST_OPTION_LABEL+row;
        item[1]=item[2]=item[5]=0xffffu;
        item[4]=0x1000u;
        item[6]=FIRST_ROW+row;
        choice.maps[row]=(u32)choice.events;
    }
    for (u32 i=0;i<ROTATION_EVENTS;++i) {
        u32 *event=choice.events[i];
        if (event[0]==0x257 || event[0]==0x25c || event[0]==0x27d) {
            event[1]=(u32)pick;
            event[2]=0;
            event[3]=0x430;
        } else if (event[0]==0x252 || event[0]==0x27f) {
            event[1]=event[2]=0;
            event[3]=0x430;
        }
    }
    return (struct z72_menu_page){choice.header,choice.callbacks};
}

static const unsigned short fallback_labels[]={FIRST_OPTION_LABEL};
static const struct z72_menu_font xpan_font={
    z72_fallback_glyphs,sizeof(z72_fallback_glyphs)/sizeof(*z72_fallback_glyphs),
    fallback_labels,sizeof(fallback_labels)/sizeof(*fallback_labels)
};

const struct z72_feature_setup z72_xpan_menu={
    .group=Z72_PHOTO_GROUP,.menu_font=&xpan_font,.label_count=LABEL_COUNT,.label=label,
    .open=open,.value=status,.bind_page=bind_page
};
