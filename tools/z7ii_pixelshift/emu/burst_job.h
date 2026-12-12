/* SPDX-License-Identifier: MIT */
/*
 * Portable test job for the emulator harness: builds a small synthetic pixel-shift burst with
 * integer code only, runs ps_core (ps_job_prepare, ps_align, ps_merge) on it and prints
 * hashes of the output. The same file builds for the bare-metal ARM harness (emu/) and for
 * the host, so the two outputs can be compared line by line. Not camera code.
 */
#ifndef EMU_BURST_JOB_H
#define EMU_BURST_JOB_H

#include <stddef.h>
#include <stdint.h>

typedef struct emu_plat {
    void (*puts)(const char *s);   /* write a string (no newline added)        */
    uint64_t (*ticks)(void);       /* monotonic counter, 0 if none              */
    uint32_t ticks_per_s;          /* counter frequency, 0 if no counter        */
} emu_plat;

/* Runs every case. mem must be at least 64-byte aligned scratch memory.
 * Returns 0 when every case returned PS_OK. */
int emu_run_all(const emu_plat *p, uint8_t *mem, size_t mem_size);

#endif
