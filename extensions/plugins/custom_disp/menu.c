/* SPDX-License-Identifier: MIT */
#include "disp.h"
#include "setup_switch.h"
#include "lcd_presets.h"
#include "menu_font.h"
#include "glyphs.h"
#include "value_pictures.h"

typedef z72_u32 u32;
enum view { ROOT, EDITOR, INFORMATION, GRID, CHOICE };
enum label { TITLE, MASTER, STANDARD, MINIMAL, COMPOSITION, EXPOSURE, PARAMETER,
             ENABLED, INFO, FRAMING, HISTOGRAM, HORIZON, HIGHLIGHTS, RESET,
             SHUTTER, APERTURE, ISO, MODE, RELEASE, FOCUS, OTHER, FOCAL,
             GRID_OFF_LABEL, FOLLOW, TWO, THIRDS, FOUR, GOLDEN, LABEL_COUNT };
enum { ROW_ID=0x36c0, GRID_VALUE_SLOT=295 };
static const unsigned char grid_styles[]={Z72_LCD_GRID_OFF,Z72_LCD_GRID_FOLLOW,Z72_LCD_GRID_TWO,
    Z72_LCD_GRID_THIRDS,Z72_LCD_GRID_FOUR,Z72_LCD_GRID_GOLDEN};
static const unsigned char counts[]={6,7,8,6};
static const unsigned short overlay_bits[]={DISP_HISTOGRAM,DISP_HORIZON,DISP_HIGHLIGHTS};

struct list {
    u32 header[6],title[32],rows[8][7],maps[8],events[8][ROTATION_EVENTS][4];
};
static struct list lists[4];
static struct setup_switch_menu choice;
static z72_open_setup_choice opener;
static u32 callbacks[5],layout[4],cursor[4],preset,first_label,*parent_status,parent_row;
static enum view current,choice_parent;

static u32 grid_row(void)
{
    u32 style=z72_lcd_grid_style(disp_components(preset));
    for (u32 i=0;i<sizeof(grid_styles);++i) if (grid_styles[i]==style) return i;
    return 0;
}

static u32 value(enum view view,u32 row)
{
    u32 flags=disp_settings();
    if (view==ROOT) {
        if (row==0) return flags&DISP_MASTER;
        return flags&(row==5 ? DISP_INFO_PAGE : 1u<<(row-1));
    }
    if (view==INFORMATION) return disp_components(preset)&(1u<<row);
    return row ? disp_components(preset)&overlay_bits[row-3] : flags&(1u<<preset);
}

static u32 boolean_status(u32 enabled) { return enabled ? 0xd2u : 0xd1u; }
static u32 status(void) { return boolean_status(disp_settings()&DISP_MASTER); }

static void refresh(void)
{
    for (u32 r=0;r<counts[ROOT];++r) lists[ROOT].rows[r][5]=boolean_status(value(ROOT,r));
    lists[EDITOR].rows[0][5]=boolean_status(value(EDITOR,0));
    lists[EDITOR].rows[1][5]=0xd7u;
    for (u32 r=3;r<=5;++r) lists[EDITOR].rows[r][5]=boolean_status(value(EDITOR,r));
    for (u32 r=0;r<counts[INFORMATION];++r)
        lists[INFORMATION].rows[r][5]=boolean_status(value(INFORMATION,r));
    /* Off is Nikon's own OFF picture; the grids use pictures composed from
     * Nikon's letters (d12 follows custom setting d12), else the text slot. */
    static const char *const grid_values[]={0,"D12","2x2","3x3","4x4","GOLD"};
    static const unsigned char grid_pictures[]={0,Z72_PICTURE_D12,Z72_PICTURE_2X2,Z72_PICTURE_3X3,
                                                Z72_PICTURE_4X4,Z72_PICTURE_GOLD};
    u32 *grid=lists[EDITOR].rows[2],row=grid_row(),picture=row ? z72_value_picture_id(grid_pictures[row]) : 0;
    grid[4]=0x1001; grid[5]=picture ? picture : row ? 0xd7 : 0xd1;
    if (row && !picture && Z72_SWITCH_WORD(0xb20287b8u+12*GRID_VALUE_SLOT)) {
        Z72_SWITCH_CALL(0x10636a07u,void,const char *,u32,u32)(grid_values[row],GRID_VALUE_SLOT,2);
        grid[4]|=8; grid[5]=GRID_VALUE_SLOT;
    }
}

static u32 *header(enum view view) { return view==CHOICE ? choice.header : lists[view].header; }
static u32 show(enum view target)
{
    u32 *previous=header(current);
    enum view source=current;
    if (target==CHOICE) choice.title[0]=lists[choice_parent].rows[cursor[choice_parent]][0];
    else if (target!=ROOT) lists[target].title[8]=first_label+STANDARD+preset;
    refresh();
    current=target; /* The native transition can invoke init synchronously. */
    u32 result=z72_setup_menu_show_child(previous,header(target),target==CHOICE ? choice.callbacks : callbacks);
    if (result) current=source;
    return result;
}

static void list_init(const u32 *page)
{
    u32 row=current==GRID ? grid_row() : cursor[current];
    u32 id=ROW_ID+16*current+row;
    if (Z72_SWITCH_CALL(0x1063bf77u,u32,void)()!=1)
        Z72_SWITCH_CALL(0x10638983u,void,const u32 *,u32)(page,id);
    Z72_SWITCH_CALL(0x1063ac0du,void,const u32 *,u32,u32)(page,id,1);
}

static void choice_init(const u32 *page)
{
    setup_switch_page_init(page,choice.title[0],ROW_ID+16*CHOICE+!value(choice_parent,cursor[choice_parent]));
}

static u32 back(u32 a,u32 b,u32 c,u32 d)
{
    (void)a;(void)b;(void)c;(void)d;
    return show(current==CHOICE ? choice_parent : current==EDITOR ? ROOT : EDITOR);
}

static int save_switch(int enabled)
{
    u32 row=cursor[choice_parent],bit;
    if (choice_parent==ROOT || (choice_parent==EDITOR && row==0)) {
        bit=choice_parent==EDITOR ? 1u<<preset : row==0 ? DISP_MASTER : DISP_INFO_PAGE;
        u32 flags=disp_settings();
        if (!disp_save_flags(enabled ? flags|bit : flags&~bit)) return 0;
        if (bit==DISP_MASTER) setup_switch_set_status(parent_status,parent_row,enabled);
        return 1;
    }
    bit=choice_parent==INFORMATION ? 1u<<row : overlay_bits[row-3];
    u32 layout_word=disp_components(preset);
    return disp_save_components(preset,enabled ? layout_word|bit : layout_word&~bit);
}

static u32 select_row(u32 row)
{
    if (current==CHOICE) return save_switch(row==0) ? show(choice_parent) : 1;
    cursor[current]=row;
    if (current==GRID) {
        u32 next=(disp_components(preset)&~DISP_GRID_MASK)|((u32)grid_styles[row]<<Z72_LCD_GRID_SHIFT);
        return disp_save_components(preset,next) ? show(EDITOR) : 1;
    }
    if (current==ROOT && row>=1 && row<=4) {
        preset=row-1; cursor[EDITOR]=0;
        return show(EDITOR);
    }
    if (current==EDITOR) {
        if (row==1) { cursor[INFORMATION]=0; return show(INFORMATION); }
        if (row==2) return show(GRID);
        if (row==6) return disp_reset_components(preset) ? show(EDITOR) : 1;
    }
    choice_parent=current;
    return show(CHOICE);
}

#define PICK(n) static u32 pick##n(u32 a,u32 b,u32 c,u32 d) \
{ (void)a;(void)b;(void)c;(void)d;return select_row(n); }
PICK(0) PICK(1) PICK(2) PICK(3) PICK(4) PICK(5) PICK(6) PICK(7)
#undef PICK
static const z72_menu_callback picks[]={pick0,pick1,pick2,pick3,pick4,pick5,pick6,pick7};

static u32 open(u32 a,u32 b,u32 c,u32 d)
{
    (void)a;(void)b;(void)c;(void)d;
    cursor[ROOT]=0; current=ROOT;
    refresh();
    return opener(lists[ROOT].header,callbacks);
}

static void bind_events(u32 events[ROTATION_EVENTS][4],u32 row,enum view view)
{
    for (u32 i=0;i<ROTATION_EVENTS;++i) {
        u32 *e=events[i];
        if (e[0]==0x257 || e[0]==0x25c || e[0]==0x27d || e[0]==0x252) {
            e[1]=(u32)picks[row]; e[2]=0; e[3]=0x430;
        } else if (e[0]==0x256 || e[0]==0x271 || e[0]==0x2cf || e[0]==0x27f) {
            e[1]=view==ROOT ? 0 : (u32)back; e[2]=0; e[3]=view==ROOT ? 0x431 : 0x430;
        }
    }
}

static const struct setup_switch_menu *prepare(u32 label,u32 *parent,u32 row,z72_open_setup_choice entry)
{
    first_label=label; parent_status=parent; parent_row=row; opener=entry;
    setup_switch_prepare(&choice,ROW_ID+16*CHOICE,picks,choice_init);
    choice.title[1]=1;
    for (u32 i=0;i<5;++i) callbacks[i]=choice.callbacks[i];
    callbacks[0]=(u32)list_init;
    const u32 *setup=(const u32 *)Z72_SETUP_MENU,*stock_layout=(const u32 *)setup[1];
    const u32 *title=(const u32 *)Z72_SWITCH_WORD(0xb18512e4u+8);
    layout[0]=7;
    for (u32 i=1;i<4;++i) layout[i]=stock_layout[i]+8;
    static const unsigned char first_row[]={MASTER,ENABLED,SHUTTER,GRID_OFF_LABEL};
    for (enum view v=ROOT;v<CHOICE;++v) {
        struct list *list=&lists[v];
        u32 count=counts[v];
        for (u32 i=0;i<6;++i) list->header[i]=setup[i];
        if (v!=ROOT) list->header[1]=(u32)layout;
        list->header[2]=(u32)list->title; list->header[3]=(u32)list->rows; list->header[4]=(u32)list->maps;
        list->header[5]=((count>7 ? 7 : count)<<16)|count;
        for (u32 i=0;i<8;++i) {
            list->title[i]=choice.title[i];
            if (v!=ROOT) list->title[8+i]=title[8+i];
            list->title[(v==ROOT ? 8 : 16)+i]=title[24+i];
        }
        list->title[0]=label+(v==INFORMATION ? INFO : v==GRID ? FRAMING : TITLE);
        list->title[1]=1;
        if (v!=ROOT) list->title[9]=1;
        for (u32 r=0;r<count;++r) {
            u32 *item=list->rows[r];
            for (u32 i=0;i<7;++i) item[i]=((const u32 *)setup[3])[i];
            item[0]=label+first_row[v]+r;
            item[1]=item[2]=0xffff;
            item[4]=v==GRID || (v==EDITOR && r==6) ? 0x1000 : 0x1001;
            item[5]=0xffff; item[6]=ROW_ID+16*v+r;
            list->maps[r]=(u32)list->events[r];
            for (u32 i=0;i<ROTATION_EVENTS;++i)
                for (u32 j=0;j<4;++j) list->events[r][i][j]=choice.events[0][i][j];
            bind_events(list->events[r],r,v);
        }
    }
    for (u32 r=0;r<2;++r) bind_events(choice.events[r],r,CHOICE);
    return &choice;
}

static const unsigned short *label(u32 language,u32 offset)
{
    static const unsigned short *const names[][LABEL_COUNT]={
        {u"Custom photo DISP pages",u"Custom pages",u"Standard",u"Minimal",u"Composition",u"Exposure",u"Information display",
         u"Page enabled",u"Shooting info",u"Framing grid",u"Histogram",u"Virtual horizon",u"Photo highlights",u"Reset preset",
         u"Shutter speed",u"Aperture",u"ISO sensitivity",u"Shooting mode",u"Release mode",u"Focus information",u"Other information",u"Focal length display",
         u"Off",u"Follow d12",u"2x2",u"3x3",u"4x4",u"Golden ratio"},
        {u"自定义照片 DISP 页面",u"自定义页面",u"标准",u"极简",u"构图",u"曝光",u"参数信息页",
         u"页面启用",u"拍摄信息",u"取景网格",u"直方图",u"水平仪",u"照片加亮",u"恢复预设",
         u"快门速度",u"光圈",u"ISO 感光度",u"拍摄模式",u"释放模式",u"对焦信息",u"其他信息",u"焦距显示",
         u"关闭",u"使用 D12",u"2x2",u"3x3",u"4x4",u"黄金分割"},
        {u"自訂照片 DISP 頁面",u"自訂頁面",u"標準",u"精簡",u"構圖",u"曝光",u"參數資訊頁",
         u"頁面啟用",u"拍攝資訊",u"取景網格",u"直方圖",u"水平儀",u"照片加亮",u"恢復預設",
         u"快門速度",u"光圈",u"ISO 感光度",u"拍攝模式",u"釋放模式",u"對焦資訊",u"其他資訊",u"焦距顯示",
         u"關閉",u"使用 D12",u"2x2",u"3x3",u"4x4",u"黃金分割"}
    };
    return names[language][offset];
}

static const unsigned short font_labels[]={HORIZON,GOLDEN};
static const struct z72_menu_font font={glyphs,sizeof(glyphs)/sizeof(*glyphs),font_labels,2};
const struct z72_feature_setup disp_menu={
    .group=Z72_SETUP_GROUP,.label_count=LABEL_COUNT,.label=label,.open=open,.value=status,
    .prepare=prepare,.menu_font=&font
};
