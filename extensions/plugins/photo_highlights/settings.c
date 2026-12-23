/* SPDX-License-Identifier: MIT */
#include "highlights.h"
#include "extension_settings.h"

static z72_u32 selected=4; /* Off, 248. */
static int valid(z72_u32 value) { return value<32 && (value&3u)!=3; }
static struct extension_settings_file file=Z72_EXTENSION_SETTINGS("ZEBRADEV",0x3152425au,valid);

z72_u32 zebra_settings(void) { return __atomic_load_n(&selected,__ATOMIC_ACQUIRE); }

static void apply(const z72_u32 *words,z72_u32 count)
{
    (void)count;
    __atomic_store_n(&selected,words[0],__ATOMIC_RELEASE);
}

static const z72_u32 defaults[]={4};
static const struct extension_settings_profile profiles[]={
    {.file=&file,.defaults=defaults,.count=1,.apply=apply},
    {0},
};

int zebra_save(z72_u32 pattern,z72_u32 threshold)
{
    if (pattern>2 || threshold>7) return 0;
    return extension_settings_save(&file,pattern|(threshold<<2));
}

__attribute__((visibility("hidden"))) const struct z72_feature z72_photo_highlights={
    .setup=&zebra_setup,.prepare_hooks=zebra_menu_ready,.install_hooks=zebra_install,
    .after_live=zebra_live,.before_display_packet=zebra_packet_update,.consume_secondary_packet=zebra_packet_cancel,
    .after_secondary_packet=zebra_packet_complete,.settings_profiles=profiles,
};
