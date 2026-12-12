# z7ii-pixelshift

Desktop tool for the Nikon Z 7II pixel-shift and multi-frame super-resolution merge. It runs
the same merge sources as the camera module (`extensions/plugins/pixel_merge/core/`), plus
two desktop-only modes used for comparison:

- `legacy`: the current in-camera merge;
- `reference`: a float implementation of the published method.

With it you can merge real NEF bursts into DNG, make synthetic bursts with known ground
truth, measure quality, and profile every stage.

The design is in `docs/advanced-pixel-shift/DESIGN.md`.

## Supported camera: Nikon Z 7II only

Every input NEF must come from a **Nikon Z 7II** (Exif Model `NIKON Z 7_2`); the reader
refuses any other body with an error that names the camera. The one exception is lens
calibration (`lenscal`), which also reads raws of other full-frame bodies through LibRaw
(below); nothing else in the tool accepts them. Settings it reads:

| Z 7II setting | Supported | NEF as read |
|---|---|---|
| Image area | FX (36x24) only | raw 8288 x 5520, image 8256 x 5504 (exactly 3:2) at left 16, top 8 (MakerNote 0x45) |
| NEF (RAW) bit depth | 14-bit only | white 16383; black from MakerNote 0x3d (1008 per channel on the Z 7II) |
| NEF (RAW) compression | Lossless compressed, Uncompressed | MakerNote 0x93 = 3 (lossless, 0x96 version 0x3046) or 10 (packed 14-bit) |
| CFA | RGGB | IFD 0x828e = 0 1 1 2 |

DX, 1:1, 5:4 and 16:9 image areas, 12-bit files and the lossy "Compressed" setting are
refused. The Z 7II has no High Efficiency RAW modes. The DNG output names the body
(Make `NIKON CORPORATION`, Model `NIKON Z 7_2`, UniqueCameraModel `Nikon Z 7II`) and uses
the Z 7II D65 ColorMatrix1 of LibRaw's `adobe_coeff` table (`13705 -6004 -1400 -5464 13568
2062 -940 1706 7618` / 10000; LibRaw's Nikon `"Z 7"` entry, which it applies to the Z 7II);
`test_nef_io` checks it against LibRaw's `cam_xyz` for the sample files. The camera-side
code needs no model check of its own: it only runs in the Z 7II C 1.70 module, and its NEF
reader (`extensions/sdk/core/nef_file.c`) accepts only the 8288 x 5520 14-bit layout.

## Build

Requirements: CMake 3.20 or later, a C11 compiler (Apple clang or upstream clang), and
optionally LibRaw (`pkg-config libraw`). LibRaw is used only to decode a real NEF as a
synthetic scene and for the cross-checks in the tests.

```sh
cmake -S tools/z7ii_pixelshift -B tools/z7ii_pixelshift/build -G Ninja
ninja -C tools/z7ii_pixelshift/build
ctest --test-dir tools/z7ii_pixelshift/build --output-on-failure
```

The build uses `-Wall -Wextra` and should produce no warnings. The core sources are also
built with `-ffreestanding -fno-builtin -Wconversion`.

The core is checked against the camera rules by `scripts/check_core.sh`. The rules are:
cortex-a9 soft-float build, no float, no runtime divide, no libc calls, no mutable statics,
and no undefined symbols. Run the script after every change in `core/`.

The end-to-end test from real NEF files is opt-in, because it writes about 350 MB for a
short time:

```sh
cmake -S tools/z7ii_pixelshift -B tools/z7ii_pixelshift/build -DZ7PS_E2E=ON
ctest --test-dir tools/z7ii_pixelshift/build -R e2e --output-on-failure
# or directly:
tools/z7ii_pixelshift/tests/e2e_small.sh tools/z7ii_pixelshift/build/z7ii-pixelshift
```

### Emulated Cortex-A run (`emu/`)

`emu/run.sh` runs the camera-flag build of the core on an emulated ARM core, bare metal,
with no Nikon firmware, and checks that the output is bit-identical to the desktop build.

```sh
brew install qemu            # about 730 MB installed
tools/z7ii_pixelshift/emu/run.sh [WORKDIR]   # needs upstream clang + ld.lld, like check_core.sh
```

What it does:

- `emu/burst_job.c` builds a small synthetic burst with integer code only (raw 288 x 208,
  active area 256 x 192, half-pixel scene, fixed-seed noise): 4 frames on the 1 px pattern, two of them 0.5 px off the nominal
  position so that alignment has work to do, and 16 frames on the 1 px x half-pixel pattern.
  It runs `ps_job_prepare`, `ps_align` and `ps_merge` for `fast` and `adaptive` (4 frames at
  scale 1, 16 frames at scale 2). It prints FNV-1a hashes of the RGB rows, the mask rows and
  every displacement field, plus the measured and true displacement at the centre.
- Host: the same file linked with `build/libps_core.a`, the desktop build (`-O3`, host CPU).
- Guest: `core/*.c` built with the module flags of `extensions/tools/module.py`
  (`--target=arm-none-eabi -mthumb -mfloat-abi=soft -Os -fPIC -ffreestanding ...`), once with
  `-mcpu=cortex-a9` (main module) and once with `-mcpu=cortex-a7`, plus `emu/start.S`,
  `emu/target.c` and `emu/emu.ld`, linked with `ld.lld` into a flat ELF.
- The images run under `qemu-system-arm -M virt -cpu cortex-a7` (both images) and
  `-M vexpress-a9 -cpu cortex-a9` (the cortex-a9 image; skip with `VEXPRESS=0`). Output and
  exit use Arm semihosting (`SVC 0xAB` in Thumb state). The run uses `-icount shift=0`, so the
  virtual clock moves 1 ns per guest instruction and the Generic Timer (`CNTPCT`/`CNTFRQ`)
  counts executed instructions. The script prints them as instruction counts per case and
  per core stage (`stage kinsn`: the core's `stage_us` profile, where 1 virtual µs is 1000
  instructions). Cortex-A9 has no Generic Timer, so the vexpress run only checks the hashes.

Example with the current core (QEMU 11.1.4; all `HASH` lines bit-identical to the host on
all three runs). The job keeps `ps_params_default`, so the local motion search is off. The
last column is the first version of the core, before the gap fixes G1/G2 of RESULTS.md:

| case | image | align (M insn) | merge (M insn) | merge, first core version |
| --- | --- | ---: | ---: | ---: |
| fast, 4 frames, scale 1, 256 x 192 | cortex-a7 | 16.1 | 45.2 | 45.1 |
| adaptive, 4 frames, scale 1 | cortex-a7 | 35.6 | 120.0 | 119.6 |
| fast, 16 frames, scale 2, 512 x 384 out | cortex-a7 | 74.6 | 502.5 | 506.2 |
| adaptive, 16 frames, scale 2 | cortex-a7 | 171.6 | 864.2 | 797.2 |
| fast, 4 frames, scale 1 | cortex-a9 on virt a7 | 17.4 | 46.8 | 46.3 |
| adaptive, 4 frames, scale 1 | cortex-a9 on virt a7 | 37.9 | 122.6 | 120.8 |
| fast, 16 frames, scale 2 | cortex-a9 on virt a7 | 80.2 | 518.9 | 514.0 |
| adaptive, 16 frames, scale 2 | cortex-a9 on virt a7 | 182.4 | 911.2 | 800.2 |

- `fast` output is unchanged by every core change since the first version; its counts move by
  up to 1.3 % because the band loop it shares is compiled differently.
- `adaptive` costs about 9 % more at 16 frames than the first version: the same-site motion
  test of G1. The dark-signal β fit changed the merge counts by at most 0.4 M and the align
  counts by at most 0.1 M.
- `adaptive` arena of this job: `arena_need` / `arena_peak` 2,351,488 / 2,051,008 bytes
  (4 frames) and 2,570,752 / 2,267,904 (16 frames).
- With the local motion search compiled in and enabled, every hash is the same (this burst is
  static, so no tile moves and the search only costs the test of the rejected tiles); the
  `adaptive` merge took 120.6 M (4 frames) and 867.3 M (16 frames) on cortex-a7, and the arena
  need grew by 832 and 704 bytes. The moved-tile path is therefore checked only host-side, by
  `ctest` and the eval matrix.

Host `HASH` lines of the current code (gap fixes and β fit in, local search off by
default). `fast` is unchanged by all of them; the `adaptive` RGB hashes changed
with the gap fixes and the β fit (before the gap fixes: `2e14643c6cec61db` at 4 frames,
`8b97c1ca34586dc6` at 16 frames; after the gap fixes, before the β fit: `ef170662bde93d51`,
`0c784c1e53556208`), the masks and fields did not. The local search did not change any hash on
this burst; with it on, the `adaptive` arena figures were 2352320 / 2051648 and 2571456 /
2268416:

```
HASH fast_f4_s1 ... arena_need=876160 arena_peak=640128 rgb=e0082a6670456fe9 mask=91b53d0c22a8c383 field=c03f84306418ea56
HASH adaptive_f4_s1 ... arena_need=2351488 arena_peak=2051008 rgb=a02db22ceae86801 mask=91b53d0c22a8c383 field=02f378ffa84b1d69
HASH fast_f16_s2 ... arena_need=1195136 arena_peak=956736 rgb=fe5ed02facef8720 mask=011842d2afcc0383 field=5ea8a278e102e9fd
HASH adaptive_f16_s2 ... arena_need=2570752 arena_peak=2267904 rgb=d89f48b94c048935 mask=a937d67bb3d07bd3 field=bd4cc48135c392e0
```

The extra `adaptive` merge instructions at 16 frames are the same-site motion test (stage
`robust` 94 M → 171 M instructions on cortex-a7).

These are **instruction counts, not camera timing**. QEMU (TCG) does not model caches,
memory latency, pipeline stalls, the camera's DRAM, card I/O or other firmware tasks, and the
MMU and caches are off in this harness. The cortex-a7 image uses the hardware `udiv`/`sdiv`
that `ps_fixed.h` allows for cores with `__ARM_FEATURE_IDIV`; the cortex-a9 image (the main
module target) uses the shift-subtract divide. The "cortex-a9 on virt a7" rows run cortex-a9 code
on the emulated cortex-a7 to get a count, since the vexpress-a9 run has no timer.

## Modes

| mode | where | alignment | reconstruction | motion |
|---|---|---|---|---|
| `fast` | core | global translation, ±2 quad px | one isotropic kernel | none |
| `adaptive` (default) | core | affine plus local residual field | anisotropic kernel classes | robustness (auto) |
| `handheld` | core | adaptive plus a wide coarse search (±16 quad px) and a dense field | as adaptive | robustness (on) |
| `legacy` | desktop | upstream global LK on the top 512 rows, 1/16 px | nearest-site placement | none |
| `reference` | desktop, float | IPOL v1.2.2-style pyramid with ICA per tile | exact exp, per-sample Ω⁻¹ | Wronski robustness |

Scale and frame rules:

- Core modes take `--scale 1|2`. The default is 2 for 16 or more frames and 1 otherwise.
- `legacy` uses its own rule: scale 1 for 4 or 8 frames, scale 2 for 16 or 32. It accepts
  only the full Z 7II geometry and 4, 8, 16 or 32 frames.
- At scale 2 with 16 or more frames, the tool sets the core kernel `k_detail` to 0.15 raw
  px instead of the 0.30 default. Those series sample a 0.5 px lattice, and the default
  blurs it.

Output follows the `ps_sink` contract: linear camera RGB, black subtracted, sensor white
mapped to 65535, not white balanced. The DNG is LinearRaw, 16 bit, uncompressed, and written
with large sequential buffered writes. Its metadata comes from the reference NEF: colour
matrix, as-shot neutral, Exif and lens. `BaselineNoise` is set to 1/sqrt(frames / scale²).

Lens metadata (details in `docs/advanced-pixel-shift/LENS_METADATA.md`, section
"Lens metadata in the pixel-shift DNG"):

- Also copied from the NEF when present: Artist, Copyright, ImageDescription (padding spaces
  removed, all-space values dropped), BodySerialNumber + CameraSerialNumber, LensSerialNumber,
  LensSpecification + LensInfo.
- Lenses in the table `core/ps_lens_db.h` (currently the Viltrox AF 35mm f/1.2 LAB Z and AF 14mm
  f/4.0 Z) get LensMake "Viltrox", a normalised LensModel and their LensSpecification; a
  lens serial that every copy writes (20013077, 0) is dropped. Matching is by the Exif
  LensModel, checked against the Exif FocalLength and ExifIFD FNumber. The Nikon LensData
  LensID is not decoded (encrypted MakerNote block).
- Lens corrections go into OpcodeList3, each opcode flagged optional: FixVignetteRadial
  (DNG 1.3) when the lens has vignetting data for the shot's f-number, then WarpRectilinear2
  (DNG 1.6), the exact Lensfun ptlens model, with three planes (R, G, B) when the lens also
  has lateral CA data. Currently only the 14 mm has data (Lensfun distortion), so its DNGs carry
  one one-plane WarpRectilinear2 (1.8e-12 px from Lensfun at the 45 MP corner). No
  approximate WarpRectilinear (DNG 1.3) fallback is written. Readers without DNG 1.6 opcode
  support skip the warp; darktable and other Lensfun-based programs can use their Lensfun
  module instead, which finds the same profile by the lens name in the DNG.
- The shot's own lens data comes first: Z bodies record the lens's vignetting and distortion
  coefficients in every NEF (raw SubIFD tag 0xc7d5 NikonNEFInfo, VignetteInfo and
  DistortionInfo). When present they give FixVignetteRadial and a one-plane
  WarpRectilinear2 for any lens, Nikkors included (the two CC0 samples get both); the table
  fills only what the NEF does not have. Layout, models, evidence and the exact conversion:
  `LENS_METADATA.md`, "Per-shot lens data from the NEF".
- The table is generated: `scripts/gen_lens_table.py --lenses data/lenses.json --lensfun
  data/lensfun/*.xml --output ../../extensions/plugins/pixel_merge/core/ps_lens_db.h`.
  `data/lensfun/` and the generated header are CC BY-SA 3.0 (Lensfun), not MIT. The ctest
  `lens_table_up_to_date` fails if the header does not match its inputs.

Licences: the code is MIT. The lens table compiled into this tool (and into the camera
module) contains Lensfun-derived data under CC BY-SA 3.0 (attribution: the Lensfun project
and its contributors). The notice is in [`NOTICE`](../../NOTICE) at the repository root and
must ship with any binary; `z7ii-pixelshift licenses` (or `--version`) prints it.

## Lens calibration (`lenscal`)

`z7ii-pixelshift lenscal` measures a lens in Lensfun's models, from Z 7II NEFs (or, for
calibration only, raws of other full-frame Nikon Z and Sony bodies) shot with in-camera
corrections off: vignetting (`pa`, one flat field per aperture), lateral CA
(`linear` or `poly3`, from high-contrast edges) and distortion (`ptlens`, from straight
lines, with guide points you click). It writes a Lensfun `<lens>` entry (Nikon Z mount, crop
factor 1) that can go to `data/lensfun/` for the DNG opcodes and be contributed to Lensfun.
Shooting guide, commands and the submission steps: `docs/advanced-pixel-shift/LENS_CALIBRATION.md`.

## CLI

```
z7ii-pixelshift merge --input DIR | --files A.NEF B.NEF ...  --output OUT.dng
      [--algorithm legacy|reference|adaptive|fast|handheld] [--scale 1|2]
      [--motion-compensation auto|on|off] [--local-motion] [--reference N]
      [--benchmark] [--bench-json F] [--bench-csv F]
      [--mask F.pgm] [--tiff F.tif] [--preview F.ppm] [--null-output] [--quiet]
```

- `--input DIR`: every `*.NEF` in DIR, sorted by name (grid order). It needs 4, 8, 16 or
  32 files.
- `--files`: an explicit list of 2 to 32 files.
- Initial guess: the MakerNote 0x54 recorded position, when it is within 1 px of nominal.
  Otherwise the nominal pattern is used.
- `--reference N`: only for the core modes. `legacy` and `reference` always use frame 0.
- `--local-motion`: turns on the per-tile local motion search of the robust core modes
  (`adaptive`, `handheld`; `ps_params.local_motion = 1`). Off by default: on held-out
  synthetic data it helped only the chart at 8 frames, did not hold at 16 frames,
  cost 0.1–0.43 dB in the motion part of every held-out image-scene run with the pixel-shift
  pattern, and makes the merge 1.5–2× slower on moving content (RESULTS.md, "Held-out validation"
  and "Local motion search made opt-in"). `eval` and `bench` take the same flag. The camera
  module never sets it.
- `--mask`: the coverage/robustness map, 255 = all frames trusted. Core modes and
  `reference` produce it; `legacy` does not.
- `--preview`: a box-downscaled PPM, at most 2048 px wide, white balanced with gamma.
- `--tiff`: the full 16-bit image. It is kept in memory: 1.1 GB at scale 2.
- `--null-output`: runs everything, including DNG generation, but writes no file. Use it
  for timing.
- Ctrl-C cancels cleanly; a second Ctrl-C exits immediately.

```
z7ii-pixelshift synth --output DIR --frames N [--scene chart|image] [--image NEF]
      [--template NEF] [--pattern pixelshift|handheld] [--iso N] [--motion]
      [--jitter PX] [--seed S]
```

- Writes a full-size synthetic burst as real NEF files (`SYN_00.NEF` …), plus `truth.json`
  with the true, nominal and recorded displacement of each frame.
- Each NEF is about 85 MB. The command refuses to run when free disk is below
  frames × 90 MB + 500 MB.
- Rendering takes about 1 minute for a static full-size scene, plus about 30 s per extra
  frame when there is motion.

```
z7ii-pixelshift eval [--frames N] [--scene chart|image] [--image NEF] [--iso N] [--motion]
      [--pattern pixelshift|handheld] [--jitter PX] [--seed S] [--scale 1|2]
      [--algorithms list] [--small | --full] [--motion-compensation auto|on|off] [--local-motion]
      [--grid-step N] [--json F] [--csv F] [--outdir DIR] [--require ALG:DB] [--verbose]
```

- Builds a synthetic burst and its ground truth in memory, then runs each algorithm.
- Prints a table with these columns:
  - PSNR on all channels and on luma, SSIM on luma, false colour;
  - PSNR-BL: PSNR on all channels against a second truth, band-limited by a 0.30 output px
    Gaussian before sampling. At scale 1 the point-sampled chart truth
    keeps energy above the raw Nyquist limit, aliased, so a 16 or 32 frame series, whose
    half-pixel samples band-limit the output, scores low against it (RESULTS.md, gap G3);
  - PSNR outside and inside the motion mask, and ghosting;
  - MTF50 on the slanted black/white edge. The edge line is fitted on rows averaged over
    5 rows, using only the part of the derivative above 4 robust sigmas of its noise; a
    per-row fit let noise at ISO 1600 flatten the fitted slope (MTF50 read about 0.05 instead
    of 0.19 at scale 2);
  - alignment error against the truth;
  - time and MP/s.
- Alignment error at the image centre comes from each mode's own measurement. For the core
  modes it is also computed over a 9×9 grid of the displacement field.
- `--small` is the default: 1024×704 active area in a 1056×736 raw frame. It skips `legacy`,
  which needs the full geometry.
- `--full` uses the full Z 7II geometry. Rendering is slow and needs a lot of RAM: about
  91 MB per frame plus the ground truth.
- On small bursts the core field grid step is 128 raw px instead of 512, so the node count
  is close to what a full frame has. `--grid-step` overrides this.
- `--require ALG:DB` makes the command exit with status 3 when that mode's PSNR is below DB.
  With `--motion` it checks the static part. The smoke tests use it.

```
z7ii-pixelshift lenscal --model NAME --focal MM [--maker NAME] [--mount NAME] [--comment TEXT]
      [--xml OUT.xml] [--vignetting RAW ...] [--vignetting-mode flat|smooth] [--smooth-tol T]
      [--illumination linear|quadratic] [--tca RAW ...] [--tca-model linear|poly3]
      [--distortion-points P.txt [--distortion-nef RAW | --distortion-pgm IMG.pgm]
       [--feature edge|line] [--search PX] [--step PX] [--write-points F.txt] [--frame WxH]]
      [--distance M,M]
z7ii-pixelshift lenscal --distortion-nef RAW --export-green LINES.pgm
z7ii-pixelshift licenses        # third-party data notice (also --version)
```

- Input: Nikon Z 7II NEFs through the tool's own reader (lossless or uncompressed 14-bit).
  When the tool is built with LibRaw, also full-frame raws of other bodies, for calibration
  only: Nikon Z FX bodies (Z 5, Z 5II, Z 6, Z 6II, Z 6III, Z 7, Z 8, Z 9, Z f) and Sony
  ILCE-7*, ILCE-9*, ILCE-1*. A file is refused if the frame is not 3:2 or Exif
  FocalLengthIn35mmFormat shows a crop mode. Lensfun's radii are relative to the frame, so the
  result applies to the Z 7II as long as the lens is the same optical design. Nikon "High
  Efficiency" NEFs (Z 8, Z 9, Z f) cannot be decoded by LibRaw 0.22.
- `--vignetting`: frames grouped by aperture (Exif FNumber); several frames of one aperture
  are fitted jointly (shared k1..k3, own level and light field each). Lensfun `pa` k1..k3 on
  the green channel with an illumination field as a nuisance term (`--illumination linear`:
  gradient; `quadratic`: also X Y and X² - Y², the default for `smooth`). `flat` (default)
  uses every unclipped block and refuses a frame with more than 5 % rms around the fit;
  `smooth` is for real photos (overcast sky, uniform ground): it keeps only blocks whose log
  level differs from the mean of their 8 neighbours by less than `--smooth-tol` (0.005).
  A radially symmetric light field (a sky brighter at the zenith, seen straight up) cannot
  be told apart from vignetting in one scene; the printed formal error does not include that.
- `--tca`: one or more frames with high-contrast edges over the whole frame; red and blue
  radial scale against green per 48 x 48 px tile, then the Lensfun `linear` (default) or
  `poly3` model.
- `--distortion-points`: straight lines as point lists (`x y` per line, blank line between
  lines, active-area pixels of the uncorrected image). With `--distortion-nef` the points are
  only guides: the tool finds the edge (`--feature edge`) or thin line (`--feature line`)
  every `--step` px (16) within `--search` px (8) of the guide on the full-resolution green.
  `--distortion-pgm` does the same on a binary PGM (8 or 16 bit) whose pixel grid is the raw
  image area, e.g. the luminance of a camera JPEG with distortion control off when the raw
  cannot be decoded. Without an image, `--frame` gives the frame size of the points
  (default 8256x5504).
- `--export-green`: writes the uncorrected full-resolution green of `--distortion-nef` as an
  8-bit PGM (8256 x 5504, about 45 MB), in the same pixel coordinates as the points file, to
  read guide points off in an image editor.
- `--distance`: focus distances written for every vignetting entry (default `10,1000`, the
  same values at near and far focus, as many Lensfun entries do).
- Output: a Lensfun database file with one `<lens>` (stdout without `--xml`), plus the
  `data/lenses.json` change that makes `gen_lens_table.py` use it.

```
z7ii-pixelshift bench [--input DIR | --files ...] [--frames N] [--algorithms list]
      [--small | --full] [--nef-dir DIR] [--stream] [--output-dir DIR] [--keep]
      [--json F] [--csv F] [--motion] [--local-motion]
```

Per-stage report:

| # | stage | measured as |
|---|---|---|
| 1 | NEF read | `fread` of whole files (preload) |
| 2 | RAW decompression | `nef_load_full`, plus the merge's memcpy reads. With `--stream`, or with `merge --benchmark`, read and decode are one measurement. |
| 3 | sample normalisation | core `NORMALIZE` |
| 4 | displacement estimation | core `ESTIMATE` |
| 5 | alignment | core `ALIGN` (field fit) |
| 6 | reconstruction | `KERNEL` + `ROBUST` + `ACCUMULATE` |
| 7 | demosaicing | n/a: joint with reconstruction (kernel regression on the CFA) |
| 8 | colour processing | `NORMALIZE_OUT` (normalise, scale to 16 bit) |
| 9 | DNG generation | header plus row conversion, excluding `fwrite` |
| 10 | storage write | `fwrite`/`fclose` time |

The report also gives:

- total time and MP/s (output MP / total);
- peak RSS (`getrusage`);
- reserved arena (`ps_job_memory`) and arena peak (heap peak for legacy and reference);
- allocations: the arena or heap count reported by the mode, plus the driver's own `malloc`
  calls;
- bytes read and written;
- storage wait (read plus write time);
- for the core modes, the noise model the core estimated on the reference frame (α, β; text
  report only).

Input options:

- Without `--input`, bench uses an in-memory synthetic burst.
- With `--nef-dir`, which needs `--full`, the synthetic burst is first written as NEFs and
  then read back. The NEFs are deleted unless `--keep` is given.
- Without `--output-dir`, the DNG is generated but not stored.

Diagnostics: set `Z7PS_DUMP_FIELD=1` to print every core displacement field (node values and
confidences) to stderr.

## Sample NEFs and work directories

Some tests and the default synthesis template use the two CC0 Z 7II samples from
[raw.pixls.us](https://raw.pixls.us/) (Nikon Z 7II): `Z72_0031.NEF` (14-bit packed) and
`Z72_0027.NEF` (14-bit lossless). They are not part of the repository. Download them into
one directory and point the environment variables below at it; the defaults are
`~/z7ii-refs/samples-rpu` and `~/z7ii-refs/work`.

| variable | used by | default |
|---|---|---|
| `Z7PS_SAMPLES` | `test_nef_io`, `test_lenscal`, `test_synth_metrics` | `~/z7ii-refs/samples-rpu` |
| `Z7PS_TEMPLATE` | `synth`, `eval`, `bench` (template NEF for synthetic bursts) | `~/z7ii-refs/samples-rpu/Z72_0031.NEF` |
| `Z7PS_WORK` | temporary files of `test_nef_io`, `test_lens`, `test_lenscal`, `test_core_common` (deleted after use) | `~/z7ii-refs/work`, else `$TMPDIR` or `/tmp` |
| `Z7PS_E2E_DIR` | `tests/e2e_small.sh` | `~/z7ii-refs/work/integrate` |

Tests that need a sample print a "skipped" line and pass when it is missing, so `ctest`
passes on a clean checkout without the samples.

## Test data

There are no real pixel-shift NEF series for the Z 7II, so test data is synthesised
(`src/synth.c`):

- **Container:** the NEF comes from a real CC0 Z 7II 14-bit uncompressed sample,
  raw.pixls.us `Z72_0031.NEF`. Only the raw strip and the MakerNote 0x54 recorded position
  are replaced. Every frame is written with an explicit recorded position, because the
  template's own position would otherwise be inherited.
- **Scene:** an analytic chart or the real image (decoded with LibRaw). The chart has a
  Siemens star, slanted black/white and colour edges, a zone plate, colour patches, bar
  groups, a gradient, and a motion zone with leaves, water, a car, a person and a cloud
  shadow.
- **Optics and sensor:** known sub-pixel displacements (nominal pattern plus Gaussian IBIS
  jitter, or random handheld offsets), a Gaussian PSF, a 1 px box aperture, RGGB sampling,
  and Poisson–Gaussian noise for the ISO.
- **Ground truth:** the same scene through the PSF and aperture, sampled at the output
  positions, with no noise, plus a motion mask.

## Limitations

- **Noise model:** an approximation, not a measured Z 7II calibration.
- **Chart content:** the chart has content above Nyquist (zone plate, bars finer than 2 px).
  On that content:
  - tile-based alignment is ambiguous;
  - `adaptive` robustness can reject correct samples, which shows up as small patches of
    reference-only demosaic;
  - `reference` aligns tiles wrongly. That is why it scores well below `fast` on the chart,
    while it is the best mode on the real-image scene.
- **Alignment error for `legacy` and `reference`:** measured only at the image centre. That
  is noisy when the centre is low-texture or periodic. On the full-size chart, `reference`
  reports a centre flow about 25 px off: the centre lies in flat chart background, where its
  tile flow is unconstrained.
- **`adaptive` on the chart:** at ISO 100 it scores below `fast` on the static chart (50.31
  against 50.77 dB at 16 frames, scale 2, small size; 0.3–3.0 dB below in every
  configuration), mostly because of robustness and anisotropic kernels on aliased cells. It
  scores above `fast` on the real-image scene (62.46 against 55.58 dB at the same setting)
  and on the chart at ISO 1600 (RESULTS.md).
- **`legacy`:** needs the full Z 7II geometry and 4, 8, 16 or 32 frames. It has no motion
  handling and no mask.
- **Lossless NEFs:** read with the identity-curve decoder only (MakerNote 0x96 version
  0x3046, which is what the Z 7II writes for 14-bit lossless). Big-endian, multi-strip and
  lossy NEFs, and NEFs from any body other than the Z 7II, are not supported.
- **Allocation count:** covers this driver's `malloc` calls plus what each mode reports. It
  does not include allocations inside libc or LibRaw.
- **Bench timing:** stages 1 and 2 are separated only in preload mode. In streaming mode
  (`merge --benchmark`, `bench --stream`) the NEF read time is included in decompression,
  and the page cache usually hides the storage time.
- **Peak RSS:** process-wide, so when bench runs several modes in one process the value is
  the running maximum.
