/* SPDX-License-Identifier: MIT */
#include "pet.h"
#include "photo_menu.h"
#include "extension_settings.h"
#include "setup_switch.h"

typedef z72_u32 u32;
enum { PET_ENABLE_ID=0x3652u };
static u32 epoch;
static int valid(u32 value) { return value<=1u; }
static struct extension_settings_file config=Z72_EXTENSION_SETTINGS("PETAF",0x31464144u,valid);
static struct setup_switch_menu choice;
static z72_open_setup_choice open_choice;
static const struct z72_feature_setup pet_menu;

u32 pet_af_enabled_epoch(void)
{
    u32 value=__atomic_load_n(&epoch,__ATOMIC_ACQUIRE);
    return value&1u ? value : 0;
}

static void apply(const u32 *words,u32 count)
{
    (void)count;
    if (words[0]!=!!pet_af_enabled_epoch()) __atomic_add_fetch(&epoch,1u,__ATOMIC_RELEASE);
}

static const u32 defaults[]={0};
static const struct extension_settings_profile profiles[]={
    {.file=&config,.defaults=defaults,.count=1,.apply=apply},
    {0},
};

static u32 status(void) { return pet_af_enabled_epoch() ? 0xd2u : 0xd1u; }

static void init(const u32 *page)
{
    setup_switch_page_init(page,choice.title[0],PET_ENABLE_ID+!pet_af_enabled_epoch());
}

static u32 open(u32 a,u32 b,u32 c,u32 d)
{
    (void)a; (void)b; (void)c; (void)d;
    return open_choice(choice.header,choice.callbacks);
}

static u32 save(u32 value)
{
    if (!extension_settings_save(&config,value)) return 1;
    z72_photo_menu_refresh_status(&pet_menu);
    return 0;
}

static u32 on(u32 a,u32 b,u32 c,u32 d)
{
    (void)a; (void)b; (void)c; (void)d;
    return save(1);
}

static u32 off(u32 a,u32 b,u32 c,u32 d)
{
    (void)a; (void)b; (void)c; (void)d;
    return save(0);
}

static const struct setup_switch_menu *prepare(u32 label,u32 *status_cell,u32 row,z72_open_setup_choice opener)
{
    (void)status_cell; (void)row;
    const z72_menu_callback actions[]={on,off};
    setup_switch_prepare(&choice,PET_ENABLE_ID,actions,init);
    choice.title[0]=label;
    choice.title[1]=1;
    open_choice=opener;
    return &choice;
}

static const struct z72_feature_setup pet_menu={
    .group=Z72_PHOTO_GROUP,
    .labels={u"Enhanced animal detection",u"增强动物识别",u"增強動物辨識"},
    .open=open,.value=status,.prepare=prepare
};

__attribute__((visibility("hidden"))) const struct z72_feature z72_pet_af={
    .setup=&pet_menu,.settings_profiles=profiles,.prepare_hooks=pet_af_ready,
    .install_hooks=pet_af_install,.diagnostics=&pet_af_diagnostics
};
