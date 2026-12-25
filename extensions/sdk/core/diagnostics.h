/* SPDX-License-Identifier: MIT */
#ifndef Z72_EXTENSION_DIAGNOSTICS_H
#define Z72_EXTENSION_DIAGNOSTICS_H

#include "z72.h"

struct z72_diagnostic_log;

/* Invoked by the manual export and after an in-camera merge. Report a bounded snapshot of feature
 * state without changing it or accessing the card. Section names, keys and
 * text values are single-line ASCII. */
struct z72_diagnostics_source {
    const char *section;
    void (*collect)(struct z72_diagnostic_log *log);
};

/* Save a numbered log without crash reports. Call from a task that may use the card. */
void z72_diagnostics_autosave(void);

void z72_diagnostics_text(struct z72_diagnostic_log *log,const char *key,const char *value);
void z72_diagnostics_u32(struct z72_diagnostic_log *log,const char *key,z72_u32 value);

#endif
