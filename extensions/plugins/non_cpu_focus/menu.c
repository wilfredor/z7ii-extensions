/* SPDX-License-Identifier: MIT */
#include "focus_assist.h"
#include "extension_settings.h"
#include "photo_menu.h"
#include "setup_switch.h"

typedef z72_u32 u32;
enum { ENABLE_ID=0x3690u };
static int valid(u32 value) { return value<=1u; }
static struct extension_settings_file config=Z72_EXTENSION_SETTINGS("MFASSIST",0x3153464du,valid);
static struct setup_switch_menu choice;
static z72_open_setup_choice open_choice;
static const struct z72_feature_setup focus_menu;

static void apply(const u32 *words,u32 count)
{
    (void)count;
    mf_assist_set_enabled(words[0]);
}

static const u32 defaults[]={1};
static const struct extension_settings_profile profiles[]={
    {.file=&config,.defaults=defaults,.count=1,.apply=apply},
    {0},
};

static u32 status(void) { return mf_assist_enabled() ? 0xd2u : 0xd1u; }

static void init(const u32 *page)
{
    setup_switch_page_init(page,choice.title[0],ENABLE_ID+!mf_assist_enabled());
}

static u32 open(u32 a,u32 b,u32 c,u32 d)
{
    (void)a;(void)b;(void)c;(void)d;
    return open_choice(choice.header,choice.callbacks);
}

static u32 save(u32 value)
{
    if (!extension_settings_save(&config,value)) return 1;
    z72_photo_menu_refresh_status(&focus_menu);
    return 0;
}

static u32 on(u32 a,u32 b,u32 c,u32 d) { (void)a;(void)b;(void)c;(void)d;return save(1); }
static u32 off(u32 a,u32 b,u32 c,u32 d) { (void)a;(void)b;(void)c;(void)d;return save(0); }

static const struct setup_switch_menu *prepare(u32 label,u32 *cell,u32 row,z72_open_setup_choice opener)
{
    (void)cell;(void)row;
    const z72_menu_callback actions[]={on,off};
    setup_switch_prepare(&choice,ENABLE_ID,actions,init);
    choice.title[0]=label;
    choice.title[1]=1;
    open_choice=opener;
    return &choice;
}

static const struct z72_feature_setup focus_menu={
    .group=Z72_PHOTO_GROUP,.labels={u"Non-CPU lens focus assist",u"非 CPU 镜头合焦辅助",u"非 CPU 鏡頭合焦輔助"},
    .open=open,.value=status,.prepare=prepare
};

__attribute__((visibility("hidden"))) const struct z72_feature z72_non_cpu_focus={
    .setup=&focus_menu,.settings_profiles=profiles,.observe_display_frame=mf_observe_frame,
    .update_live=mf_before_live,.after_live=mf_after_live,
    .before_live_idle=mf_before_live,.after_live_idle=mf_after_live
};
