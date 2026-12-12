/* SPDX-License-Identifier: MIT */
#ifndef Z72_LENS_EXIF_H
#define Z72_LENS_EXIF_H

#include "z72.h"

enum lens_exif_result {
    LENS_EXIF_WRITTEN,     /* A new Exif IFD was appended and IFD0 now points to it. */
    LENS_EXIF_CURRENT,     /* Known lens, tags already hold the table values. */
    LENS_EXIF_OTHER,       /* LensModel not in the table: nothing was opened for writing. */
    LENS_EXIF_LAYOUT,      /* Not a Z 7II NEF layout this code understands. */
    LENS_EXIF_OPEN,
    LENS_EXIF_CHANGED,     /* The file changed between the read and write passes. */
    LENS_EXIF_APPEND,      /* Append failed: the original Exif IFD is still referenced. */
    LENS_EXIF_REOPEN,
    LENS_EXIF_COMMIT,      /* Pointer write failed: the original pointer was written back. */
    LENS_EXIF_RESULTS
};

/* Path of a closed NEF on the card, for example "B:\DCIM\100NZ7_2\DSC_0001.NEF". */
enum lens_exif_result lens_exif_rewrite(const char *path);

struct z72_feature_setup;
int lens_exif_enabled(void);
void lens_exif_load(void);
int lens_exif_start(void);
extern const struct z72_feature_setup lens_exif_menu;

#endif
