/* SPDX-License-Identifier: MIT */
/* Lens identification and DNG lens metadata for ps_core output (freestanding, integer only).
 *
 * The lens table itself is generated data (ps_lens_db.h, CC BY-SA 3.0 because it contains
 * Lensfun-derived coefficients), produced by tools/z7ii_pixelshift/scripts/gen_lens_table.py
 * from tools/z7ii_pixelshift/data/lenses.json and Lensfun-format XML files. Only ps_lens.c
 * includes it. This header and ps_lens.c are MIT.
 *
 * Matching: the Exif LensModel string first (ASCII case, spaces and '/' ignored), then the Nikon
 * LensData LensID when the caller has one. Either way the focal length and the f-number of
 * the shot must fit the lens (focal within 1 mm of the lens range, f-number not wider than
 * 0.95 x the maximum aperture), so a wrong string or a shared LensID cannot select a lens
 * that does not fit the shot.
 *
 * Lens corrections are written as DNG OpcodeList3 (big-endian, DNG 1.6.0.0 chapter 6), in
 * this order, each flagged optional (flags bit 0):
 *   1. FixVignetteRadial (opcode 3, DNG 1.3) when the lens has vignetting data for the shot's
 *      f-number: gain = 1 + k0 r^2 + k1 r^4 + k2 r^6 + k3 r^8 + k4 r^10, r = 1 at the
 *      farthest corner, the pixel is multiplied by the gain (DNG SDK dng_vignette_radial_function).
 *      The table holds one gain per 1/3-stop f-number, interpolated from the Lensfun "pa"
 *      calibration by gen_lens_table.py the way Lensfun interpolates it.
 *   2. WarpRectilinear2 (opcode 14, DNG 1.6) when the lens has distortion and/or lateral CA
 *      data: the Lensfun ptlens model exactly (its radial polynomial has odd powers), one
 *      plane, or three planes (R, G, B) when Lensfun TCA data exists (the TCA model composed
 *      with the distortion, exact up to r^14).
 * Vignetting comes first: Lensfun measures it on the uncorrected (distorted) frame.
 * Why optional: a reader older than DNG 1.6 cannot apply WarpRectilinear2. The DNG SDK skips
 * an optional opcode whose version is newer than the reader and throws a bad-format error
 * for a required one (dng_opcode::AboutToApply, dng_opcode_Unknown::Apply); a required 1.6
 * opcode would also force DNGBackwardVersion 1.6 (dng_opcode_list::MinVersion counts only
 * required opcodes), so every older reader would refuse the file. Readers that know an
 * opcode apply it whatever the flag says. There is no approximate even-polynomial
 * WarpRectilinear (opcode 1) fallback: it cannot follow ptlens (about 4 px off at the corner
 * for the 14 mm); readers without DNG 1.6 opcodes can use their Lensfun module instead.
 * Coefficients are for a 3:2 frame centred on the optical axis (the full Z 7II frame, 1x or
 * 2x); other geometries get no opcode.
 */
#ifndef PS_LENS_H
#define PS_LENS_H

#include <stdint.h>
#include "ps_dng.h"

enum {
    PS_LENS_NAME = 48,          /* bytes per name, NUL included */
    PS_LENS_MATCHES = 3,
    PS_LENS_SERIALS = 2,
    PS_LENS_WARP_TERMS = 15,    /* WarpRectilinear2 kr0..kr14 (r^0..r^14)        */
    PS_LENS_WARP_PLANES = 3,
    PS_LENS_VIG_TERMS = 5,      /* FixVignetteRadial k0..k4                       */
    PS_LENS_VIG_STOPS = 32,     /* f-numbers with a vignetting gain per lens      */
    /* header 16 + N + planes x (15 kr, kt0, kt1, min, max radius) + centre + reciprocal flag */
    PS_LENS_WARP2_BYTES_1 = 16 + 4 + 1 * 19 * 8 + 2 * 8 + 4,
    PS_LENS_WARP2_BYTES_3 = 16 + 4 + 3 * 19 * 8 + 2 * 8 + 4,
    PS_LENS_VIGNETTE_BYTES = 16 + 5 * 8 + 2 * 8,             /* header + k0..k4 + centre */
    PS_LENS_OPCODES_MAX = 4 + PS_LENS_VIGNETTE_BYTES + PS_LENS_WARP2_BYTES_3
};

typedef struct ps_lens_vignette {
    uint16_t fnumber_n, fnumber_d;          /* the f-number this gain is for (e.g. 56/10)  */
    uint64_t k[PS_LENS_VIG_TERMS];          /* FixVignetteRadial k0..k4, IEEE-754 bits     */
} ps_lens_vignette;

typedef struct ps_lens_entry {
    char make[16];                          /* Exif LensMake written to the DNG            */
    char model[PS_LENS_NAME];               /* Exif LensModel written to the DNG           */
    char match[PS_LENS_MATCHES][PS_LENS_NAME]; /* LensModel strings the lens writes        */
    uint16_t lens_id;                       /* Nikon LensData LensID, 0 = unknown          */
    uint8_t lens_id_shared;                 /* the ID is also used by another lens         */
    uint8_t warp_planes;                    /* WarpRectilinear2 planes: 0 none, 1, or 3 (R, G, B) */
    uint32_t spec[8];                       /* LensSpecification: 4 rationals (n, d)       */
    uint32_t constant_serial[PS_LENS_SERIALS]; /* LensSerialNumber values shared by every copy */
    uint32_t warp_aspect[2];                /* frame w:h the coefficients are for          */
    uint64_t warp_kr[PS_LENS_WARP_PLANES][PS_LENS_WARP_TERMS]; /* kr0..kr14 per plane, IEEE bits */
    int32_t ptlens_e8[3];                   /* source ptlens a, b, c times 1e8 (exact)     */
    int32_t tca_e8[6];                      /* source TCA vr, vb, cr, cb, br, bb times 1e8 (linear: kr, kb, 0...) */
    uint32_t hugin_scale_e8;                /* corner radius / Lensfun r = 1, times 1e8    */
    uint32_t vig_error_e9;                  /* max |gain x Lensfun pa - 1| over the stops, x1e9 */
    uint32_t vig_count;                     /* entries used in vig[]                       */
    ps_lens_vignette vig[PS_LENS_VIG_STOPS];/* ascending f-number                          */
} ps_lens_entry;

/* Number of entries and entry i (0 when out of range). */
uint32_t ps_lens_count(void);
const ps_lens_entry *ps_lens_at(uint32_t index);

/* Find the lens. lens_model may be 0, lens_id 0 = unknown. focal/fnumber with d == 0 or
 * n == 0 are not checked. Returns 0 when nothing fits. */
const ps_lens_entry *ps_lens_find(const char *lens_model, uint32_t lens_id, ps_urational focal,
                                  ps_urational fnumber);

/* The vignetting gain for a shot at `fnumber`: the table stop nearest in stops, if it lies
 * within 1/6 stop. 0 when the lens has no vignetting data or the f-number is unknown or
 * outside the calibrated range. */
const ps_lens_vignette *ps_lens_vignette_for(const ps_lens_entry *lens, ps_urational fnumber);

/* Serialise OpcodeList3 for an image of width x height (the stage 3 image, before any
 * DefaultCrop) shot at `fnumber`. Returns the byte count, 0 when the lens has no
 * correction data for the shot, the geometry does not match, or cap is too small. */
uint32_t ps_lens_opcode_list3(const ps_lens_entry *lens, uint32_t width, uint32_t height,
                              ps_urational fnumber, uint8_t *out, uint32_t cap);

/* 1 when an Exif LensSerialNumber string carries no information: empty, only zeros or
 * spaces, or a value the lens is known to write on every copy. */
int ps_lens_serial_is_constant(const ps_lens_entry *lens, const char *serial);

/* Apply the lens to DNG metadata that the caller has filled from the NEF:
 *   - lens == 0: only drops a lens serial that is empty or only zeros;
 *   - otherwise: LensMake/LensModel/LensSpecification from the table, the lens serial
 *     dropped when constant, and OpcodeList3 written for m->width x m->height at
 *     m->fnumber. */
void ps_lens_apply(const ps_lens_entry *lens, ps_dng_meta *m);

#endif
