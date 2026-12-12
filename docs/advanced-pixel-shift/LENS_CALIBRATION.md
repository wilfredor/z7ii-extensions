# Lens calibration on the Nikon Z 7II (Lensfun models)

`z7ii-pixelshift lenscal` measures vignetting, lateral chromatic aberration (TCA) and
distortion of a lens from NEFs shot on a **Nikon Z 7II**, in the models of the Lensfun lens
database. The result is a Lensfun `<lens>` entry that

1. can be contributed to Lensfun (data under CC BY-SA 3.0), so darktable, RawTherapee and
   every other Lensfun-based program get the lens, and
2. goes into `tools/z7ii_pixelshift/data/lensfun/`, from where `gen_lens_table.py` turns it
   into DNG opcodes for the pixel-shift DNGs (FixVignetteRadial, three-plane
   WarpRectilinear2; LENS_METADATA.md).

Written for the two Viltrox lenses of this project, the **AF 35mm F1.2 LAB Z** and the
**AF 14mm F4.0 Air Z**, but it works for any Z-mount prime on the Z 7II. Only the Z 7II is
accepted (Exif Model `NIKON Z 7_2`, raw 8288 x 5520, active area 8256 x 5504 at left 16 /
top 8, RGGB, black 1008, white 16383); other bodies are refused because the frame geometry
and Lensfun's normalisation (crop factor 1, 3:2) are fixed to it.

## What is measured, and how

All fits work on linear raw data: black level subtracted, no demosaicing, no white balance.
The colour planes are the Z 7II Bayer sites (R, mean of the two greens, B) at their true
positions inside the 2 x 2 quad. The optical centre is the frame centre (as in Lensfun).

| Defect | Lensfun model (`lensfun.h`) | Normalisation (Lensfun `modifier.cpp`) | Method |
|---|---|---|---|
| Vignetting | `pa`: observed = ideal x (1 + k1 r² + k2 r⁴ + k3 r⁶) | r = 1 at the frame corner | One flat field per aperture. Green plane in 16 x 16 blocks (32 x 32 px; about 44,000 blocks), clipped blocks dropped. Model level x (1 + gx X + gy Y) x V(r): the linear gradient absorbs uneven light. Gauss-Newton on relative residuals with Huber weights. |
| TCA | `linear`: r_R = kr r_G, r_B = kb r_G; `poly3`: r_R = r_G (br r_G² + cr r_G + vr) | poly3: r = 1 at half the short side (Hugin scale) | For every 48 x 48 px tile with edges (about 19,000 on a full checkerboard), the radial shift δ that best explains R(q) = α G(q - δ u) + β (Gauss-Newton, Keys cubic interpolation of G, u = radial direction). Then a weighted, robust (Huber) fit of the model over all tiles. Same for blue. |
| Distortion | `ptlens`: r_d = r_u (a r_u³ + b r_u² + c r_u + 1 - a - b - c) | r = 1 at half the short side (Hugin scale) | Points along lines that are straight in the scene. Each point is undistorted with the current a, b, c (Newton), every line gets a total least squares fit, and Levenberg-Marquardt minimises the perpendicular distances. One pass of 3.5 sigma outlier rejection. |

Sources for the conventions: Lensfun `libs/lensfun/modifier.cpp` (coordinate systems:
"for the vignetting model pa, r = 1 is the corner of the image", Hugin models r = 1 at half
the height), `mod-color.cpp` (pa applied as 1 + k1 r² + k2 r⁴ + k3 r⁶ on the uncorrected
image; `rescale_polynomial_coefficients` with hypot(36, 24) / crop / 2), `mod-subpix.cpp`
(TCA: `ModifyCoord_TCA_Linear` multiplies by kr / kb, poly3 `Rd = Ru (b Ru² + c Ru + v)`,
applied after the distortion), `mod-coord.cpp` (ptlens), `include/lensfun/lensfun.h.in`
(model formulas), `data/db/lensfun-database.dtd` (the XML written here validates against
it).

### Accuracy on synthetic Z 7II frames (`test_lenscal`, part of ctest)

The test renders full-size Z 7II raw frames (8288 x 5520, RGGB, black 1008, shot and read
noise) with known defects and runs the same code as the command:

| Case | Truth | Result |
|---|---|---|
| Vignetting, in memory and through a real Z 7II NEF container (copy of the CC0 sample `Z72_0031.NEF` with the raw strip replaced, read back by `nef_io`) | pa -0.7180 0.2649 -0.1015 (1.167 EV at the corner) x a 3 % / -1.5 % gradient | max \|V/V_true - 1\| = 4.4e-5 over the frame, corner 1.1668 EV (truth 1.1668), gradient 0.0300 / -0.0150 |
| TCA, linear | kr 1.00030, kb 0.99960 (+1.49 / -1.98 px at the corner) | kr 1.0003001, kb 0.9996000; model error at most 0.0003 px |
| TCA, poly3 | vr 1.0002 cr 0.0002 br -0.0001 / vb 0.9997 cb -0.0001 bb 0.00005 | poly3 within 0.0013 px over the frame (the linear model is 0.27 px off on this truth) |
| Distortion, exact point lists | Lensfun 14 mm ptlens a 0.03431 b -0.11264 c 0.09647 (-46 px at the corner) | a, b, c to 1e-12, radius error 1.8e-12 px |
| Distortion, from the image: thin dark lines, guide points up to 2.5 px off | same | 30 lines, 7,250 points, straightness rms 0.046 px, radius error at most 0.005 px |
| Distortion, from the image: edges (crossing grid), guides up to 2.5 px off | same | 7,271 points, rms 0.115 px, radius error at most 0.070 px |

The Lensfun XML written by the command is read back by `gen_lens_table.py` in the same test.
What the test cannot show is how real shots behave (light falloff of the wall, focus,
texture); the command prints residuals and warnings for that (below).

## Camera settings (Z 7II)

Same for every shot:

- **Photo shooting menu > Vignette control: Off.**
- **Photo shooting menu > Auto distortion control: Off.**
- **Photo shooting menu > Diffraction compensation: Off.**
  These settings act on JPEGs and are recorded for raw converters; with them off nothing
  in the file or in a converter's "as shot" path corrects the lens behind the tool's back.
- Image quality **NEF (RAW)**, NEF (RAW) recording **Lossless compressed** (or
  Uncompressed), **14-bit**. Image area **FX (36 x 24)**. (Lossy compressed and 12-bit
  NEFs are rejected by the reader.)
- ISO 64 to 200. Active D-Lighting off (it changes the exposure), Long exposure NR off.
- Tripod, VR off, electronic front-curtain shutter or 2 s self-timer.
- Nothing else in the frame should move (people, leaves) for TCA and distortion shots.

## Shooting checklist (en español)

**Ajustes:** Control de viñeta **Off**, Control automático de distorsión **Off**,
Compensación de difracción **Off**, NEF (RAW) **sin pérdida** (o sin comprimir), **14 bits**,
zona de imagen **FX**, ISO 64–200, trípode, VR apagado, obturador con primera cortinilla
electrónica o temporizador de 2 s. Todas las fotos con la Z 7II.

### 1. Viñeteo (una foto por diafragma)

- Superficie **uniforme y sin textura**: una pared blanca mate iluminada de forma pareja (sin
  sol directo, sin manchas de luz), o mejor un difusor: papel blanco o metacrilato opal
  pegado delante del objetivo y apuntado a un cielo nublado uniforme.
- **Desenfoca** a propósito (enfoque manual a la distancia mínima si apuntas a una pared
  lejana, o a infinito si la pared está muy cerca) para que no quede ninguna textura.
- Exposición: modo A con el diafragma fijo; ajusta la compensación para que el centro quede
  alto en el histograma **sin quemar nada** (la herramienta avisa si hay más de 0,1 % de
  píxeles saturados). +1 a +1,7 EV sobre la medición suele ir bien.
- No muevas la cámara ni la luz entre fotos; una foto por diafragma, en paradas completas:
  - **Viltrox AF 35mm F1.2 LAB Z:** f/1.2, 1.4, 2, 2.8, 4, 5.6, 8, 11, 16.
  - **Viltrox AF 14mm F4.0 Air Z:** f/4, 5.6, 8, 11, 16, 22.
  (Si el objetivo cierra menos de lo que dice la lista, para en su diafragma mínimo; la
  herramienta toma el diafragma del Exif.)
- Opcional: repetir la serie enfocada a la distancia mínima; da una segunda `distance` en
  el XML. Sin eso se escribe el mismo viñeteo para cerca (10 m) y lejos (1000 m), como en
  muchas entradas de Lensfun.

### 2. Aberración cromática lateral (TCA)

- Un motivo con **bordes negros/blancos nítidos en todo el encuadre, incluidas las
  esquinas**: un tablero de ajedrez impreso en papel mate que llene el cuadro, o una fachada
  con muchas aristas contra un cielo nublado. Para el 14 mm el motivo tiene que ser grande o
  estar cerca, porque tiene que llenar todo el cuadro.
- Enfoque preciso (con lupa en el visor), f/5.6 a f/8 (la TCA depende poco del diafragma;
  Lensfun guarda un solo valor por focal).
- 2 o 3 fotos, moviendo un poco la cámara entre ellas; la herramienta promedia.
- Sin sobreexponer los blancos.

### 3. Distorsión (líneas rectas)

- Algo con **muchas líneas rectas que crucen todo el encuadre, sobre todo cerca de los bordes
  y las esquinas**: una fachada moderna, un muro de ladrillo o azulejos, marcos de ventanas,
  una cuadrícula impresa grande. Las líneas solo tienen que ser rectas en la realidad; no
  hace falta que la cámara esté perfectamente frontal.
- Distancia de enfoque típica de uso: **35 mm**: unos 3 a 10 m; **14 mm**: unos 2 a 5 m.
  f/8, enfoque preciso.
- 1 o 2 fotos.
- Luego, en el ordenador (ver "Distortion: picking guide points" abajo): exportar el verde
  con `--export-green`, abrir el PGM en GIMP u otro editor y anotar 4 a 10 puntos sobre cada
  línea (más en el 14 mm, que curva más), de 15 a 30 líneas, horizontales y verticales,
  repartidas por todo el cuadro, sin limitarse al centro.

### 4. Antes de irte

- Revisa en la cámara que las fotos de viñeteo no tengan zonas quemadas y que las de TCA y
  distorsión estén bien enfocadas en las esquinas.
- Guarda los NEF de cada objetivo en carpetas separadas (`35/vignetting`, `35/tca`,
  `35/distortion`, igual para `14/`).

## Commands

Build the tool first (tools/z7ii_pixelshift/README.md). The model string is the name the
entry gets in Lensfun and in the DNG. For the 14 mm use Lensfun's existing name, so the new
data joins the existing entry: `Viltrox AF 14mm f/4.0 Z/FE`. For the 35 mm (not in Lensfun
yet) use the name the DNG already writes: `Viltrox AF 35mm f/1.2 LAB Z`.

```sh
T=tools/z7ii_pixelshift/build/z7ii-pixelshift

# 35 mm: everything
$T lenscal --maker Viltrox --model "Viltrox AF 35mm f/1.2 LAB Z" --focal 35 \
    --vignetting 35/vignetting/*.NEF \
    --tca 35/tca/*.NEF \
    --distortion-points 35/lines.txt --distortion-nef 35/distortion/DSC_0001.NEF --feature edge \
    --xml viltrox_35mm_f1.2_lab_z7ii.xml

# 14 mm: vignetting and TCA (Lensfun already has its distortion)
$T lenscal --maker Viltrox --model "Viltrox AF 14mm f/4.0 Z/FE" --focal 14 \
    --vignetting 14/vignetting/*.NEF --tca 14/tca/*.NEF \
    --xml viltrox_14mm_f4_z7ii.xml
```

What the output says and what to watch:

- Per NEF: body, lens string, focal length, f-number, clipped samples.
- Vignetting per aperture: k1 k2 k3, falloff at the corner in EV, the fitted light gradient,
  the rms around the fit and the blocks used. Above 2 % rms the tool warns (texture, dust,
  uneven light); above 5 % it refuses the frame. A gradient above a few percent means the
  light was uneven; the fit removes a linear gradient, but a curved one ends up in k1..k3.
- TCA per frame: kr, kb, the shift at the corner in px, tiles used, rms of the tile shifts.
  Frames of the same lens should agree to about 1e-5 in kr and kb.
- Distortion: a, b, c, lines and points used, points rejected, the straightness rms before
  and after (it should drop from several px to about 0.1-0.3 px on real shots), and the
  distortion at the corner in px (negative = barrel).
- `--tca-model poly3` writes the three-term model; keep `linear` (default) unless poly3
  clearly lowers the rms in the printout of several frames.

### Distortion: picking guide points

```sh
$T lenscal --distortion-nef 35/distortion/DSC_0001.NEF --export-green 35/lines.pgm
```

writes the uncorrected full-resolution green channel (8256 x 5504, 8-bit, square-root tone
curve). Open it in an image editor that shows the pointer position in pixels (GIMP: the
bottom-left corner of the window) and write the points into a text file:

```
# 35 mm, DSC_0001.NEF: x y in pixels of the PGM
# line 1: roof edge, top of the frame
212 318
1650 287
4100 270
6600 284
8050 310

# line 2: left window frame
...
```

One point per line of text, a blank line between straight lines, `#` for comments. The
points only need to lie within a few pixels of the edge or thin line (`--search`, 8 px by
default): with `--distortion-nef` the tool finds the feature every 16 px along the guide
(`--feature edge` for the boundary between a dark and a bright area, `--feature line` for a
thin dark or bright line such as a grout line), then fits. `--write-points found.txt` saves
what it found, to check against the image. Without `--distortion-nef`, the points themselves
are used, so they must then be precise (zoom in to 400 % or more).

Hints: use 4 to 10 guide points per line (more where it bends, near the corners of the
14 mm); avoid lines that pass through the centre (they carry no information); cover the
corners. Lines must be continuous edges: if an edge is interrupted (a drainpipe in front of
a wall), split it into two lines.

## Putting the result into the DNG table

The command prints the change for `data/lenses.json`. For the 35 mm:

1. Copy the XML to `tools/z7ii_pixelshift/data/lensfun/viltrox_35mm_f1.2_lab_z7ii.xml`.
2. In `data/lenses.json`, entry "Viltrox AF 35mm f/1.2 LAB Z": set `"lensfun_model":
   "Viltrox AF 35mm f/1.2 LAB Z"` and `sources.calibration` to the line the tool printed.
3. From `tools/z7ii_pixelshift`:
   `python3 scripts/gen_lens_table.py --lenses data/lenses.json --lensfun data/lensfun/*.xml
   --output ../../extensions/plugins/pixel_merge/core/ps_lens_db.h`
4. Add the file to NOTICE (CC BY-SA data list), rebuild, run ctest (the
   `lens_table_up_to_date` test picks up every XML in `data/lensfun/`), `check_core.sh` and
   the module build.

For the 14 mm only step 1 (another file name), 3 and 4: its `lensfun_model` already names
the Lensfun entry. The generator merges entries of the same model from all XML files
(Lensfun distortion + your TCA and vignetting). Two different entries of the same kind
(say, a second distortion) stop it with an error; remove one.

The DNG then carries FixVignetteRadial for the shot's f-number (one gain per 1/3 stop,
interpolated like Lensfun does) and a three-plane WarpRectilinear2 (distortion + TCA).

## Submitting to Lensfun

Lensfun keeps third-party lenses such as Viltrox in `data/db/misc.xml` of
<https://github.com/lensfun/lensfun>; the existing 14 mm entry came in through a GitHub issue
with uploaded calibration data (issue #2859, noted in `data/lensfun/viltrox_14mm_misc.xml`).

1. Check the XML: `xmllint --noout --dtdvalid lensfun-database.dtd your.xml` with
   `data/db/lensfun-database.dtd` from a Lensfun checkout. (The files written by `lenscal`
   validate.)
2. Test it locally: copy the file to Lensfun's user database directory
   (`~/.local/share/lensfun/` on Linux) and use darktable's or RawTherapee's lens module, and check a few real
   photos: straight lines straight, no colour fringes at the corners, even sky.
3. Open an issue (or a pull request that adds the `<lens>` block, or merges the new
   `<tca>` / `<vignetting>` lines into the existing 14 mm entry, in `data/db/misc.xml`) at
   <https://github.com/lensfun/lensfun>. Say that it was measured on a Nikon Z 7II with the
   corrections off, which apertures and distances, and attach two or three sample NEFs
   (one per kind). The comment `<!-- Taken with Nikon Z 7II -->` is already in the file.
4. Data accepted into Lensfun is under CC BY-SA 3.0, the licence of the database; the files
   in `data/lensfun/` of this repository are under the same licence and listed in NOTICE.

Lensfun also runs a calibration service that computes the entry from uploaded RAW files
(linked from <https://lensfun.github.io/>); the shooting rules above match what it asks for,
so the same NEFs can be uploaded there as a cross-check.

## Limits

- Primes only (one focal length per entry), crop factor 1, the full FX frame.
- Vignetting uses the green channel; Lensfun has one vignetting set for all channels.
- TCA does not depend on the aperture in Lensfun; shoot it at f/5.6 to f/8.
- Distortion needs the guide points; the automatic part only refines them. A fully automatic
  line detector was judged too fragile for facades with clutter.
- Focus distance is not read from the NEF (MakerNote not decoded); the distances in the XML
  come from `--distance`.
- Nothing here runs on the camera, and nothing reads or writes camera firmware.
