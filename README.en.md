# Z7II Extensions

English | [简体中文](README.zh-CN.md) | [Quick Start](docs/quick-start.md#english)

A native C extension framework for the Nikon Z 7II running C 1.70. The camera loads the module from a memory card at startup. Flash the host firmware once, then update the extensions by replacing the module on the card.

This repository is a fork of [JKWTCN/z7ii-extensions](https://github.com/JKWTCN/z7ii-extensions). The extension framework, the host firmware tools and every feature marked "Hardware verified" below are the upstream project's work. The upstream README is in Simplified Chinese; that text, with the fork's two table rows, is kept in [README.zh-CN.md](README.zh-CN.md). What the fork adds is described in [This fork](#this-fork).

## This fork

The `advanced-pixel-shift` branch adds experimental pixel-shift and lens-metadata work on top of upstream v0.33.0 (`3fa532f`). Overview: [docs/advanced-pixel-shift/README.md](docs/advanced-pixel-shift/README.md).

**Status: built and tested on a desktop computer and in emulation only. None of it has run on a camera.** The emulated camera uses synthetic sensor data, and every image-quality number in the results compares against a synthetic ground truth. The files under `releases/` are upstream's v0.33.0 release and do not contain these additions; no module with them is published. Building such a module and loading it on a camera is untested and at your own risk.

- **Advanced pixel-shift merge.** Two extra rows in the **Output format** page of the pixel-shift merge, "DNG advanced: fast" and "DNG advanced: adaptive". They run `ps_core`, a freestanding integer merge (sub-pixel alignment with an affine model plus a local field, structure-tensor kernels, motion robustness), and write a LinearRaw DNG. The four upstream formats are unchanged and stay the default. Z 7II only (FX image area, 14-bit NEF). [Design](docs/advanced-pixel-shift/DESIGN.md) · [Camera integration](docs/advanced-pixel-shift/CAMERA_INTEGRATION.md) · [Results](docs/advanced-pixel-shift/RESULTS.md) · [Safety tests and first use on a camera](docs/advanced-pixel-shift/SAFETY.md) · [Prior art](docs/advanced-pixel-shift/PRIOR_ART.md)
- **Desktop tool `tools/z7ii_pixelshift`.** Runs the same merge sources on Z 7II NEFs, plus two desktop-only comparison modes (`legacy`, the upstream in-camera merge, and `reference`, a float implementation of the published method). It makes synthetic bursts with known ground truth, measures quality, profiles every stage, fits lens calibrations (`lenscal`) and runs the core on emulated Cortex-A7 and Cortex-A9 cores, where its output is bit-identical to the desktop build. Built with CMake and tested with `ctest` on macOS (Apple M1); `tools/z7ii_pixelshift/scripts/check_core.sh` checks the camera rules of the core (no float, no runtime divide, no libc calls, no mutable statics). Desktop timings are not camera timings. [Tool README](tools/z7ii_pixelshift/README.md)
- **Viltrox lens data.** Normalised lens names, LensInfo and DNG lens-correction opcodes in the advanced DNG for the Viltrox AF 35mm F1.2 LAB Z and AF 14mm F4.0 Air Z. Sources: the 14 mm distortion is an excerpt of the Lensfun database (measured on a Z6III); the 14 mm vignetting was fitted from one public raw sample of the lens's FE version; the 35 mm vignetting was converted from the coefficients that Z 8 NEFs of a public sample gallery record. No image is distributed. This lens table is under CC BY-SA 3.0, not MIT; see [NOTICE](NOTICE). [Lens metadata](docs/advanced-pixel-shift/LENS_METADATA.md) · [Lens calibration](docs/advanced-pixel-shift/LENS_CALIBRATION.md)
- **Per-shot lens corrections.** Z bodies record in each NEF the vignetting and distortion coefficients the lens reports for that shot (tag `NikonNEFInfo`, 0xc7d5: VignetteInfo and DistortionInfo). The advanced DNG uses them first, as FixVignetteRadial and WarpRectilinear2 opcodes, and falls back to the lens table. [Per-shot lens data](docs/advanced-pixel-shift/LENS_METADATA.md#per-shot-lens-data-from-the-nef-nikonnefinfo)
- **`lens_exif` plugin (opt-in).** A Photo Shooting Menu setting, "Viltrox lens name in NEF", off by default, that writes the standard Exif LensMake and LensModel of the two Viltrox lenses into each saved NEF. It never writes the Nikon MakerNote. [In-camera NEF rewrite](docs/advanced-pixel-shift/LENS_METADATA.md#in-camera-nef-rewrite-lens_exif)
- **Z 7II emulation.** [wilfredor/qemu-expeed](https://github.com/wilfredor/qemu-expeed/tree/z7ii) (branch `z7ii`) is a fork of [abaeyens/qemu-expeed](https://github.com/abaeyens/qemu-expeed), which emulates the Z 6II. The fork adds a `-M z7ii` machine: with the C 1.70 firmware it boots to live view, and a shutter press writes a JPEG or a 14-bit NEF. The sensor is a software model that feeds a fixed scene (a sample NEF scaled to the exposure), so the images are synthetic sensor data. The emulated Z 7II boots with the module on the card (22 of 22 test boots pass); an in-camera merge has not completed end to end in the emulator yet, because the firmware's file calls fail there. [Emulation status](docs/advanced-pixel-shift/EMULATION_Z7II.md)

Firmware: neither this repository nor the qemu-expeed fork contains or redistributes Nikon firmware. Download `Z7_2_0170.bin` (Z 7II) or `Z6_2_0170.bin` (Z 6II) yourself from Nikon's download site.

Licences: the fork's code is under the same [MIT License](LICENSE) as upstream. The Lensfun-derived lens data is under CC BY-SA 3.0 ([NOTICE](NOTICE)). qemu-expeed and its fork are under GPL-2.0-or-later.

## Features

| Feature                                                                          | Description                                                                                                                                                                                                                                     | Status             |
| -------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------ |
| [Framing grid](docs/framing-grid.md)                                              | Off, 2×2, 3×3, 4×4, and Golden ratio, with persistent settings                                                                                                                                                                               | Hardware verified  |
| [Exposure graph and virtual horizon](docs/histogram-horizon.md) | Histogram or luma waveform for photo live view, movie standby, and recording, with graph overlay on the photo virtual horizon page | Hardware verified |
| [Virtual horizon style](docs/virtual-horizon.md#english) | Select the central Type A display, Type B edge scales, or the Z 7II Type C display in the Setup Menu | Hardware verified |
| [Portrait display](docs/portrait-ui.md)                                           | Rear-screen photo/video information, audio meters, i menu, and histogram rotate with the camera                                                                                                                                                 | Hardware verified  |
| [Upside-down photo playback](docs/inverted-playback.md)                           | Automatically rotates JPG and NEF photos upright. The dedicated Playback Menu switch is on by default.                                                                                                                                          | Hardware verified  |
| [Photo shooting highlights](docs/photo-highlights.md)                             | Independent photo highlight stripes on LCD and EVF, with two patterns and eight thresholds                                                                                                                                                      | Hardware verified  |
| [Custom DISP pages](docs/custom-disp.md)                                          | Photo LCD page selection, four presets, eight shooting-information controls, native scrolling lists, and the native information display                                                                                                         | Hardware verified  |
| [Focal length display](docs/focal-length.md)                                      | Live focal length for electronically reporting manual-zoom lenses, with an independent DISP switch                                                                                                                                              | Hardware verified  |
| [Battery percentage display](docs/battery-percent.md)                             | Transparent-background percentage inside the rear-screen battery icon in photo and movie modes. The global switch defaults to off.                                                                                                              | Hardware verified  |
| [Extended movie recording](docs/movie-recording-limit.md)                         | Ordinary movies beyond 29:59; 38:52 continuous recording verified at 1080/60p                                                                                                                                                                   | Hardware verified  |
| [Movie slow shutter](docs/movie-slow-shutter.md#english)                          | Extends shutter speeds up to one second in movie mode M for supported FX 1080p and 4K settings                                                                                                                                                  | Hardware verified  |
| [RAW video recording](docs/movie-raw.md#english)                                  | In-camera RAW12 ZRV, with optional simultaneous standard video recording, file splitting, and CinemaDNG export                                                                                                                                  | Hardware verified  |
| [Open Gate video](docs/movie-open-gate.md#english)                                | In-camera 2058×1372, 25p, 3:2 FX video. Select from the Movie Shooting Menu or the i menu.                                                                                                                                                     | Hardware verified  |
| [Increase video bitrate](docs/movie-bitrate.md#english)                           | The Movie Shooting Menu offers higher bitrates for eight stock high-quality modes. A 1080p60 motion clip went from 50.11 to 62.45 Mbps.                                                                                                         | Hardware verified  |
| [Automatic video orientation](docs/video-rotation.md#english)                     | Locks orientation when each MOV or MP4 file opens and writes it to the video track                                                                                                                                                              | Hardware verified  |
| [Flexible Color](docs/flexible-color.md#english)                                  | SD-based NP3 B slots in the photo i menu, with live preview and startup restoration                                                                                                                                                             | Hardware verified  |
| [Pre-capture](docs/jpeg-pre-capture.md)                                           | JPEG or RAW+JPEG, four time windows, half-press or AF-ON to start, and one H+ burst through full press                                                                                                                                          | Hardware verified  |
| [Trap focus](docs/trap-focus.md#english)                                          | Releases on camera-confirmed focus, with button or continuous detection and a selectable shot count                                                                                                                                             | Hardware verified  |
| [Silent shutter sound](docs/shutter-sound.md)                                     | Custom WAV clips from SD, with preview, five volume levels, and continuous-release controls                                                                                                                                                     | Hardware verified  |
| [Filtered playback](docs/filtered-playback.md)                                    | Filter full-frame and thumbnail playback by protection, image type, rating, and date                                                                                                                                                            | Hardware verified  |
| [AF-area shortcuts](docs/af-area-shortcut.md)                                     | Assign photo AF-area shortcuts to eight buttons through native Custom controls; press once to switch and keep the selected area                                                                                                                  | Hardware verified  |
| [Photo f2 Custom controls](docs/f2-custom-controls.md#english) | Assign stock Fn1/Fn2 functions to the playback, release mode, and delete buttons. The camera diagram highlights the selected button. | Hardware verified |
| Double-press ISO shortcut                                                        | The Setup Menu shows the current state on the right. Open the item and choose ON or OFF. When enabled, press ISO twice within 350 ms to switch between Auto and manual ISO. The setting is stored in `EXTENSIONS/ISO.CFG` on the module card. | Hardware verified  |
| [Custom wide-area AF (C1/C2)](docs/custom-wide-area-af.md#english)                | Set width, height, and subject detection for two photo AF presets. Select them with the i menu, command dials, or button shortcuts                                                                                                              | Hardware verified  |
| [Subject tracking](docs/subject-tracking.md#english)                              | Start tracking with a half-press or AF-ON in photo AF-C. The targeting reticle returns after power-up                                                                                                                                           | Hardware verified  |
| [AF-C focus confirmation](docs/afc-focus-feedback.md#english) | The focus box turns green in photo AF-C, and the confirmation tone follows the camera's beep settings | Hardware verified |
| [Aircraft AF](docs/aircraft-af.md#english)                                        | Aircraft detection in photo AF-S and AF-C, with auto-area, wide-area, C1/C2, and offline evaluation results                                                                                                                                     | Hardware verified  |
| [Vehicle AF](docs/vehicle-af.md#english)                                          | Vehicle detection in photo AF-S and AF-C, with auto-area, wide-area, C1/C2, and offline evaluation results                                                                                                                                      | Hardware verified  |
| [USB external recognition](docs/usb-external-af.md#english)                      | ZBridge detects birds locally via USB OTG in photo AF-S and AF-C, with wide-area, auto-area, and C1/C2 support                                                                                                                                   | Hardware verified  |
| [Photo capture status icons](docs/photo-capture-status.md)                        | Shows pixel shift, pre-capture, and trap focus status in live view                                                                                                                                                                              | Hardware verified  |
| [Export log](docs/firmware-version.md#导出日志--export-log)                       | Saves startup and movie diagnostics to the module card from the Setup Menu                                                                                                                                                                      | Hardware verified  |
| [Bird AF](docs/bird-af.md#english)                                                | Bird detection with wide-area and auto-area photo AF-S and AF-C, AF-ON, and resizable C1/C2 presets                                                                                                                                             | Hardware verified  |
| [Reacquire after occlusion](docs/focus-improvements.md#reacquire-after-occlusion) | Helps reacquire a briefly occluded subject in photo AF-C. The Photo Shooting Menu switch is off by default.                                                                                                                                     | Hardware verified  |
| [Pixel shift shooting](docs/pixel-shift.md#english)                               | Use in-body sensor shift to capture 4, 8, 16 or 32 NEFs for in-camera or NX Studio merging                                                                                                                                                      | Hardware verified  |
| [Advanced pixel-shift merge](docs/advanced-pixel-shift/README.md)                | Two extra merge formats, "DNG advanced: fast" and "DNG advanced: adaptive" (sub-pixel alignment, motion-robust merge), plus a desktop tool for Z 7II NEFs. Experimental, added by this fork | Not tested on camera |
| [Viltrox lens metadata](docs/advanced-pixel-shift/LENS_METADATA.md)               | Normalised lens names, LensInfo and Lensfun-based DNG opcodes for the Viltrox AF 35mm F1.2 LAB Z and AF 14mm F4.0 Air Z in the advanced DNG; optional `lens_exif` setting "Viltrox lens name in NEF" (off by default) writes the Exif lens names into NEFs. Experimental, added by this fork | Not tested on camera |
| [Wi-Fi settings](docs/wifi-settings.md)                                           | One submenu for region selection and an optional 80 MHz AP switch; 5 GHz STA and Wi-Fi 5 AP                                                                                                                                                     | Hardware verified  |
| [FTP upload](docs/ftp-upload.md#english)                                          | Select photos and videos from both cards in one grid and batch upload with an optional 4 MiB send buffer                                                                                                                                        | Hardware verified  |
| [Browser gallery](docs/browser-gallery.md#english)                                | Browse CFexpress/XQD and SD photos, filter by card, rating, protection, or date, and download original JPG and NEF files                                                                                                                        | Hardware verified  |
| [Composition reference](docs/composition-reference.md#english)                    | Choose from six thumbnails, edit and upload via a browser, and press a button for an adjustable-opacity overlay in photo live view                                                                                                              | Hardware verified  |
| [Menu localization](docs/menu-localization.md)                                    | English, Simplified Chinese, and Traditional Chinese labels for the extension settings                                                                                                                                                          | Hardware verified  |

## Known issues

- The module loads more slowly at startup from an SD card than from a CFexpress Type B (CFB) card. We recommend using a CFB card for the module.
- Automatic video orientation is currently unavailable in the native playback menu. Players that support orientation metadata can display the video in its recorded orientation. [Automatic video orientation](docs/video-rotation.md#english)
- The Z 7 II sensor lacks dual data paths, so live view may stutter or skip frames when pre-capture starts.
- During playback, pre-capture photos may temporarily show “Cannot display this file” because the camera registers them before writing them to the card. They become viewable once writing finishes. Some pre-capture frames may be dropped if writes cannot keep up.
- Measurements from user-submitted photos suggest that the Z 7II's in-body vibration reduction system may produce half-pixel shifts outside the target range of 0.5 ± 0.05 pixels. Run in-camera automatic calibration on your own camera before trying pixel shift, and ideally run it again before shooting. [Calibration guide](docs/IBIS-calibration.md#why-calibrate)
- Pixel shift shooting records uncompressed 14-bit NEFs and merges them in-camera to TIF, NEFX, JPEG, or DNG. On a computer, you can merge the NEFs into NEFX with Parsek and export from NX Studio. [Pixel shift shooting](docs/pixel-shift.md#english) · [Camera measurements](docs/pixel-shift-measurements.md) · [Download Parsek NEFX for Windows x64](releases/parsek-nefx-gui.exe)
- Enabling pre-capture switches the camera to H+ and silent photography. Enabling pixel shift switches the camera to single-frame release and enables silent photography and vibration reduction. Turning either feature off restores the previous settings.
- The camera cannot play back 3:2 Open Gate videos. Play them on another device.
- The camera plays 4K slow-shutter videos faster than recorded. Use an external player for correct playback. 1080p slow-shutter videos play at the intended speed in-camera.
- USB external recognition currently requires the [ZBridge Android app](https://github.com/JKWTCN/ZBridge). Disconnect the USB cable before viewing photos taken with this feature on the camera.

**Flash at your own risk. Modified firmware and native modules may cause crashes, data loss, hardware damage, or an unbootable camera (bricking), potentially requiring professional repair.** Successful testing does not guarantee safety on every camera or in every situation.

Proceed with caution: back up your data, verify the camera model, firmware version, and file checksums, ensure sufficient battery charge, and never interrupt a firmware update. Do not proceed unless you understand and accept these risks. This project is provided without warranty; see the [MIT License](LICENSE).

See the Wi-Fi settings [operating-region limits and risk notices](docs/wifi-settings.md#important-limits-and-risk-notice--使用限制与风险声明). Choose the actual operating region; hardware tests do not certify wireless compliance.

Extended recording can still stop or cause the camera to shut down because of overheating; see the [feature documentation](docs/movie-recording-limit.md).

## Checking the module and host firmware versions

Open **Setup Menu → Custom firmware version** to see the module and host firmware versions. On `1.70-r4` or `1.70-r5`, `BIN: SD` or `BIN: CFB` identifies the card that supplied the module at startup. [Version screen documentation](docs/firmware-version.md)

![Host firmware version](docs/images/host-firmware-version.jpg)

## Installation

Install this repository's loader host before using extensions. Hosts `1.70-r4` and `1.70-r5` load from SD or CFexpress Type B. Earlier hosts load from SD. On `1.70-r5`, place the matching `Z72SLV.BIN` beside `Z72APP.BIN` on the same card to use the second EXPEED 6 for Bird, Aircraft, and Vehicle AF. [Download the Windows host firmware builder](releases/build-master.exe) · [Dual EXPEED 6 subject AF](docs/bird-af.md#v0320-双-expeed-6--dual-expeed-6)

For instructions on building the firmware update package yourself, see [Building](#building).

1. Wait for card access to finish, turn off the camera, and remove the memory card.
2. Copy `Z72APP.BIN` to the root of the card you want to load from. Put companion files such as shutter sounds, composition references, and NP3 presets on the same card. v0.30.0 stores its settings under `EXTENSIONS/` on that card. See [configuration and update steps](docs/quick-start.md#copy-the-module). [Download Z72APP.BIN](releases/latest/Z72APP.BIN)
3. Reinsert the card and battery, wait until the card access lamp next to the **i** button goes out, then turn on the camera.

[Latest release](releases/latest/) · [Version](releases/latest/VERSION) · [SHA-256 checksums](releases/latest/SHA256SUMS)

When both cards are ready and contain `Z72APP.BIN`, hosts `1.70-r4` and `1.70-r5` give SD priority. The module uses settings and companion files from the card that supplied it at startup.

Fully power down before replacing or removing the module, and only load trusted modules.

## Building

To build the combined module, use Python 3.12 with LLVM’s `clang` and `ld.lld` on your PATH. Use Clang with `#embed` support and choose an output file that does not already exist.

```powershell
python -B extensions/build_modules.py --output artifacts/Z72APP.BIN
```

Add `--slave-output artifacts/Z72SLV.BIN` to also build the companion module for the second EXPEED 6.

Feature implementations are in `extensions/plugins/`. The module SDK, shared interfaces, and linker script are in `extensions/sdk/`. The loader source is in `host/`. [Build manifest](extensions/build_modules.py)

Host `1.70-r4` accepts up to **4 MiB per `Z72APP.BIN` file** and **12 MiB for the image plus BSS**.

Download [build-master.exe](releases/build-master.exe) for the standalone Windows GUI ([SHA-256](releases/SHA256SUMS)). It builds the `1.70-r5` dual EXPEED 6 host and writes the complete update and a JSON verification report. It selects Chinese or English from the Windows display language. On-camera tests verified companion-module startup from SD and separately verified offload for Bird and Vehicle AF on CFexpress. Its Rust source is in `tools/build-master`.

Build the desktop application with Rust on Windows:

```powershell
Push-Location tools/build-master
cargo build --release
Pop-Location
```

Run `tools/build-master/target/release/build-master.exe`, select the original C 1.70 update package and a new output filename, then click **Build host firmware**. The Windows x64 MSVC build links the C runtime statically.

With Python 3.12 and LLVM `clang`, `ld.lld`, `llvm-objcopy`, and `llvm-nm`, `tools/build-master.py` builds the `1.70-r5` dual EXPEED 6 update from the original C 1.70 package and writes a JSON verification report.

```powershell
New-Item -ItemType Directory -Force artifacts | Out-Null
python -B tools/build-master.py --stock-package "path/to/original/Z7_2_0170.bin" --output artifacts/Z7_2_0170.bin
```

`tools/build.py` provides another entry point for building the same `1.70-r5` update.

```powershell
New-Item -ItemType Directory -Force artifacts | Out-Null
python -B tools/build.py --stock-package "path/to/original/Z7_2_0170.bin" --output artifacts/Z7_2_0170.bin
```

Both scripts extract the two EXPEED 6 firmware members from the original package and verify the inputs, generated images, and complete output by SHA-256. They unpack the result again to verify every member. The fixed package header digest applies to the current `1.70-r5` build. Choose a new output filename and supply the original firmware package locally. The repository does not contain the original firmware or generated update packages.

## License

[MIT](LICENSE) © 2026 JKWTCN. Upstream: [JKWTCN/z7ii-extensions](https://github.com/JKWTCN/z7ii-extensions). The supplemental menu glyphs for trap focus, silent shutter sound, filtered playback, and the browser gallery carry their own [font license](releases/menu-font-license.txt). The lens table of the advanced pixel-shift merge contains data derived from the Lensfun database under CC BY-SA 3.0; see [NOTICE](NOTICE).
