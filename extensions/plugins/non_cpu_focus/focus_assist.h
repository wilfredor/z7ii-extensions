/* SPDX-License-Identifier: MIT */
#ifndef Z72_FOCUS_ASSIST_H
#define Z72_FOCUS_ASSIST_H

#include "inline_call.h"

enum mf_direction { MF_DIRECTION_NONE, MF_DIRECTION_FARTHER, MF_DIRECTION_NEARER };

int mf_assist_enabled(void);
void mf_assist_set_enabled(z72_u32 value);
z72_u32 mf_session(void);
void mf_before_live(void);
void mf_after_live(void);
void mf_observe_frame(z72_u32 route,z72_u32 frame);
enum z72_inline_result mf_phase_install(void);
enum mf_direction mf_phase_direction(z72_u32 session,z72_u32 time);

#endif
