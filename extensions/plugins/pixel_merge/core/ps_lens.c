/* SPDX-License-Identifier: MIT */
/*
 * ps_lens.c: lens identification and DNG lens metadata (see ps_lens.h).
 *
 * The table (ps_lens_db.h) is generated CC BY-SA 3.0 data; this file is MIT code.
 * Opcode layout (big-endian, DNG 1.6.0.0 chapter 6 and the DNG SDK dng_opcode_list::Spool):
 *   list:   u32 count, then per opcode: u32 id, u32 DNG version, u32 flags, u32 param bytes,
 *           params.
 *   FixVignetteRadial (id 3, 1.3.0.0): k0..k4, cx, cy (doubles); param bytes 56
 *           (dng_opcode_FixVignetteRadial::ParamBytes).
 *   WarpRectilinear2 (id 14, 1.6.0.0): u32 N; per plane 15 x kr, kt0, kt1,
 *           min_valid_radius, max_valid_radius (doubles); cx, cy; u32 reciprocalRadial.
 * Doubles are the IEEE-754 bit patterns from the table, so no floating point is needed.
 */
#include "ps_lens.h"
#include "ps_lens_db.h"

_Static_assert(PS_LENS_OPCODES_MAX <= PS_DNG_OPCODE_LIST3_MAX, "OpcodeList3 fits ps_dng_meta");

enum {
    LENS_OP_FIX_VIGNETTE_RADIAL = 3, LENS_OP_WARP_RECTILINEAR2 = 14,
    LENS_FLAG_OPTIONAL = 1,
    LENS_DNG_1_3 = 0x01030000, LENS_DNG_1_6 = 0x01060000,
    LENS_RAT_MAX = 1u << 26,         /* operands are reduced below this before products */
    LENS_FNUM_MAX = 1u << 15         /* f-number operands for the stop comparison        */
};

#define LENS_DOUBLE_HALF 0x3fe0000000000000ull   /* 0.5 */
#define LENS_DOUBLE_ONE  0x3ff0000000000000ull   /* 1.0 */

uint32_t ps_lens_count(void)
{
    return PS_LENS_DB_COUNT;
}

const ps_lens_entry *ps_lens_at(uint32_t index)
{
    return index < PS_LENS_DB_COUNT ? &ps_lens_db[index] : 0;
}

/* Length without trailing spaces (NEF ASCII fields can be padded). */
static uint32_t lens_trimmed_len(const char *s, uint32_t max)
{
    uint32_t n = 0;
    while (n < max && s[n]) ++n;
    while (n && s[n - 1u] == ' ') --n;
    return n;
}

/* Lens names are compared ignoring ASCII case, spaces and '/', so the spellings seen for the
 * same lens ("f/1.2" / "F1.2", "14mm" / "14 mm", "VILTROX" / "Viltrox") match. The strings in
 * the table come from other Z bodies (LENS_METADATA.md); the focal length and f-number checks
 * of lens_fits still decide. */
static int lens_name_skip(char c)
{
    return c == ' ' || c == '/';
}

static char lens_name_fold(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}

static int lens_name_eq(const char *nef, uint32_t len, const char *name)
{
    if (!name[0] || len >= 256u) return 0;
    uint32_t i = 0, k = 0;
    for (;;) {
        while (i < len && lens_name_skip(nef[i])) ++i;
        while (k < PS_LENS_NAME && name[k] && lens_name_skip(name[k])) ++k;
        int nef_end = i >= len, name_end = k >= PS_LENS_NAME || !name[k];
        if (nef_end || name_end) return nef_end && name_end;
        if (lens_name_fold(nef[i]) != lens_name_fold(name[k])) return 0;
        ++i;
        ++k;
    }
}

/* Keep n/d with both below LENS_RAT_MAX (same value to a relative 2^-25 at worst). */
static void lens_rat_reduce(uint32_t *n, uint32_t *d)
{
    while (*n >= LENS_RAT_MAX || *d >= LENS_RAT_MAX) { *n >>= 1; *d >>= 1; }
}

/* The shot's focal length and f-number fit the lens (unknown values are not checked). */
static int lens_fits(const ps_lens_entry *e, ps_urational focal, ps_urational fnumber)
{
    if (focal.n && focal.d) {
        uint32_t fn = focal.n, fd = focal.d;
        lens_rat_reduce(&fn, &fd);
        if (!fd) return 0;
        /* min - 1 mm <= focal <= max + 1 mm */
        uint64_t lo_n = e->spec[0], lo_d = e->spec[1], hi_n = e->spec[2], hi_d = e->spec[3];
        if (!lo_d || !hi_d) return 0;
        if (lo_n > lo_d && (uint64_t)fn * lo_d < (lo_n - lo_d) * fd) return 0;
        if ((uint64_t)fn * hi_d > (hi_n + hi_d) * fd) return 0;
    }
    if (fnumber.n && fnumber.d) {
        uint32_t an = e->spec[4], ad = e->spec[5];
        /* the wider of the two maximum apertures */
        if (e->spec[7] && (uint64_t)e->spec[6] * ad < (uint64_t)an * e->spec[7]) { an = e->spec[6]; ad = e->spec[7]; }
        if (an && ad) {
            uint32_t nn = fnumber.n, nd = fnumber.d;
            lens_rat_reduce(&nn, &nd);
            if (!nd) return 0;
            /* f-number >= 0.95 x maximum aperture: 20 n ad >= 19 an nd */
            if (20u * (uint64_t)nn * ad < 19u * (uint64_t)an * nd) return 0;
        }
    }
    return 1;
}

const ps_lens_entry *ps_lens_find(const char *lens_model, uint32_t lens_id, ps_urational focal,
                                  ps_urational fnumber)
{
    if (lens_model) {
        uint32_t len = lens_trimmed_len(lens_model, 256);
        if (len) {
            for (uint32_t i = 0; i < PS_LENS_DB_COUNT; ++i) {
                const ps_lens_entry *e = &ps_lens_db[i];
                int hit = lens_name_eq(lens_model, len, e->model);
                for (uint32_t k = 0; !hit && k < PS_LENS_MATCHES; ++k)
                    hit = lens_name_eq(lens_model, len, e->match[k]);
                /* A string that names a lens decides: a shot that does not fit it is not
                 * matched by ID either. */
                if (hit) return lens_fits(e, focal, fnumber) ? e : 0;
            }
        }
    }
    if (!lens_id) return 0;
    for (uint32_t i = 0; i < PS_LENS_DB_COUNT; ++i) {
        const ps_lens_entry *e = &ps_lens_db[i];
        if (e->lens_id != lens_id) continue;
        /* A shared ID needs the focal length to tell the lenses apart. */
        if (e->lens_id_shared && !(focal.n && focal.d)) continue;
        if (lens_fits(e, focal, fnumber)) return e;
    }
    return 0;
}

static uint8_t *lens_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
    return p + 4;
}

static uint8_t *lens_be64(uint8_t *p, uint64_t v)
{
    p = lens_be32(p, (uint32_t)(v >> 32));
    return lens_be32(p, (uint32_t)v);
}

static uint8_t *lens_opcode(uint8_t *p, uint32_t id, uint32_t version, uint32_t params)
{
    p = lens_be32(p, id);
    p = lens_be32(p, version);
    p = lens_be32(p, LENS_FLAG_OPTIONAL);
    return lens_be32(p, params);
}

/* f-number ratio max(x, y) / min(x, y) as an unreduced fraction hi/lo, x = xn/xd, y = yn/yd
 * (all operands < 2^16, so hi and lo < 2^32). */
static void lens_stop_ratio(uint32_t xn, uint32_t xd, uint32_t yn, uint32_t yd, uint64_t *hi, uint64_t *lo)
{
    uint64_t a = (uint64_t)xn * yd, b = (uint64_t)yn * xd;
    if (a >= b) { *hi = a; *lo = b; } else { *hi = b; *lo = a; }
}

const ps_lens_vignette *ps_lens_vignette_for(const ps_lens_entry *lens, ps_urational fnumber)
{
    if (!lens || !lens->vig_count || !fnumber.n || !fnumber.d) return 0;
    uint32_t n = fnumber.n, d = fnumber.d;
    while (n >= LENS_FNUM_MAX || d >= LENS_FNUM_MAX) { n >>= 1; d >>= 1; }
    if (!n || !d) return 0;
    const ps_lens_vignette *best = 0;
    uint64_t best_hi = 0, best_lo = 1;
    uint32_t count = lens->vig_count < PS_LENS_VIG_STOPS ? lens->vig_count : PS_LENS_VIG_STOPS;
    for (uint32_t i = 0; i < count; ++i) {
        const ps_lens_vignette *v = &lens->vig[i];
        if (!v->fnumber_n || !v->fnumber_d) continue;
        uint64_t hi, lo;
        lens_stop_ratio(n, d, v->fnumber_n, v->fnumber_d, &hi, &lo);
        /* smaller ratio = closer in stops: hi/lo < best_hi/best_lo (products < 2^64) */
        if (!best || hi * best_lo < best_hi * lo) { best = v; best_hi = hi; best_lo = lo; }
    }
    if (!best) return 0;
    /* within 1/6 stop: ratio <= 2^(1/6) = 1.12246..., i.e. 10000 hi <= 11225 lo */
    if (best_hi * 10000u > best_lo * 11225u) return 0;
    return best;
}

uint32_t ps_lens_opcode_list3(const ps_lens_entry *lens, uint32_t width, uint32_t height,
                              ps_urational fnumber, uint8_t *out, uint32_t cap)
{
    if (!lens || !out || !width || !height) return 0;
    if (!lens->warp_aspect[0] || !lens->warp_aspect[1] ||
        (uint64_t)width * lens->warp_aspect[1] != (uint64_t)height * lens->warp_aspect[0]) return 0;
    const ps_lens_vignette *vig = ps_lens_vignette_for(lens, fnumber);
    uint32_t planes = lens->warp_planes;
    if (planes != 1u && planes != 3u) planes = 0;
    uint32_t count = 0, bytes = 4;
    if (vig) { ++count; bytes += PS_LENS_VIGNETTE_BYTES; }
    if (planes) { ++count; bytes += planes == 3u ? PS_LENS_WARP2_BYTES_3 : PS_LENS_WARP2_BYTES_1; }
    if (!count || cap < bytes) return 0;

    uint8_t *p = lens_be32(out, count);
    if (vig) {
        p = lens_opcode(p, LENS_OP_FIX_VIGNETTE_RADIAL, LENS_DNG_1_3, PS_LENS_VIGNETTE_BYTES - 16u);
        for (unsigned i = 0; i < PS_LENS_VIG_TERMS; ++i) p = lens_be64(p, vig->k[i]);
        p = lens_be64(p, LENS_DOUBLE_HALF);                     /* cx */
        p = lens_be64(p, LENS_DOUBLE_HALF);                     /* cy */
    }
    if (planes) {
        uint32_t params = (planes == 3u ? PS_LENS_WARP2_BYTES_3 : PS_LENS_WARP2_BYTES_1) - 16u;
        p = lens_opcode(p, LENS_OP_WARP_RECTILINEAR2, LENS_DNG_1_6, params);
        p = lens_be32(p, planes);                               /* 1: all colours; 3: R, G, B */
        for (uint32_t c = 0; c < planes; ++c) {
            for (unsigned i = 0; i < PS_LENS_WARP_TERMS; ++i) p = lens_be64(p, lens->warp_kr[c][i]);
            p = lens_be64(p, 0);                                /* kt0 */
            p = lens_be64(p, 0);                                /* kt1 */
            p = lens_be64(p, 0);                                /* min_valid_radius 0.0 */
            p = lens_be64(p, LENS_DOUBLE_ONE);                  /* max_valid_radius 1.0 */
        }
        p = lens_be64(p, LENS_DOUBLE_HALF);                     /* cx */
        p = lens_be64(p, LENS_DOUBLE_HALF);                     /* cy */
        p = lens_be32(p, 0);                                    /* reciprocalRadial: no */
    }
    return (uint32_t)(p - out) == bytes ? bytes : 0;
}

int ps_lens_serial_is_constant(const ps_lens_entry *lens, const char *serial)
{
    if (!serial) return 1;
    uint32_t len = lens_trimmed_len(serial, 64);
    uint32_t start = 0;
    while (start < len && serial[start] == ' ') ++start;
    if (start == len) return 1;
    int zero = 1, digits = 1;
    uint64_t value = 0;
    for (uint32_t i = start; i < len; ++i) {
        char ch = serial[i];
        if (ch != '0') zero = 0;
        if (ch < '0' || ch > '9') { digits = 0; continue; }
        if (value <= 0xffffffffull) value = value * 10u + (uint64_t)(ch - '0');
    }
    if (zero) return 1;
    if (!lens || !digits || value > 0xffffffffull) return 0;
    for (uint32_t k = 0; k < PS_LENS_SERIALS; ++k)
        if (lens->constant_serial[k] && lens->constant_serial[k] == (uint32_t)value) return 1;
    return 0;
}

void ps_lens_apply(const ps_lens_entry *lens, ps_dng_meta *m)
{
    if (!m) return;
    if (m->lens_serial && ps_lens_serial_is_constant(lens, m->lens_serial)) m->lens_serial = 0;
    if (!lens) return;
    m->lens_make = lens->make;
    m->lens_model = lens->model;
    for (unsigned i = 0; i < 4u; ++i) {
        m->lens_spec[i].n = lens->spec[2u * i];
        m->lens_spec[i].d = lens->spec[2u * i + 1u];
    }
    m->has_lens_spec = 1;
    m->opcode_list3_bytes = ps_lens_opcode_list3(lens, m->width, m->height, m->fnumber,
                                                 m->opcode_list3, PS_DNG_OPCODE_LIST3_MAX);
}
