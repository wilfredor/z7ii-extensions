/* SPDX-License-Identifier: MIT */
#ifndef Z72_PHOTO_XPAN_H
#define Z72_PHOTO_XPAN_H
#include "features.h"

enum z72_viewfinder_area {
    Z72_VIEW_ORIGINAL=0, Z72_VIEW_XPAN=1, /* Existing XPANVIEW.CFG values. */
    Z72_VIEW_SQUARE, Z72_VIEW_5_4, Z72_VIEW_4_3, Z72_VIEW_16_9,
    Z72_VIEW_2_1, Z72_VIEW_239_100, Z72_VIEW_COUNT
};

z72_u32 z72_xpan_area(void);
int z72_xpan_save(z72_u32 value);
extern __attribute__((visibility("hidden"))) const struct z72_feature_setup z72_xpan_menu;

#endif
