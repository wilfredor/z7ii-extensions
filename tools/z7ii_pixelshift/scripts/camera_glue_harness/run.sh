#!/usr/bin/env bash
# Host harness for the camera glue (extensions/plugins/pixel_merge/advanced.h).
# Builds output.c + advanced.h + SDK nef_file.c on the host with every firmware call
# (CALL/Z72_CARD_CALL/WORD) routed to host stubs, then:
#   1. compares adv_read_rows (forward, overlapping, edge and random requests) with the
#      desktop nef_io reader on one NEF;
#   2. runs merge_write_image(MERGE_DNG_FAST/ADAPTIVE) with every frame mapped to that NEF
#      and prints an FNV-1a hash of the DNG pixel data (the header is skipped);
#   3. with COMPARE=1, runs the desktop tool on the same input, hashes its pixel data and
#      compares the lens tags of the two DNG headers (LensMake, LensModel, LensInfo,
#      LensSpecification, OpcodeList3): "lens tags camera == desktop" or a list of differences.
# Usage: run.sh NEF WORKDIR   (WORKDIR is created; nothing is written to the card or repo)
# Env: FRAMES (default 4), HARNESS_POOL_FREE (simulate pool 0 free bytes),
#      HARNESS_CANCEL_AT (cancel at this percent), HARNESS_HEADER_OUT (save the first written
#      chunk, the DNG header, to this path). "$W/harness dng FRAMES NEF" runs the legacy DNG.
set -eu
NEF="$1"; W="$2"; FRAMES="${FRAMES:-4}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../../.." && pwd)"
E="$ROOT/extensions"; T="$ROOT/tools/z7ii_pixelshift"
mkdir -p "$W/pm" "$W/inc"
cp "$E"/plugins/pixel_merge/*.h "$E"/plugins/pixel_merge/output.c "$W/pm/"
ln -sfn "$E/plugins/pixel_merge/core" "$W/pm/core"
cp "$E/sdk/storage/card_read.h" "$W/inc/"; cp "$E/sdk/core/nef_file.c" "$W/"
cp "$HERE/harness.c" "$HERE/harness.h" "$HERE/tailhash.c" "$W/"
python3 - "$W" <<'PY'
import sys
W=sys.argv[1]
def sub(p,a,b):
    s=open(p).read(); assert a in s, (p,a); open(p,'w').write(s.replace(a,b))
sub(W+'/pm/pixel_merge.h','#define WORD(a) (*(volatile z72_u32 *)(a))','#define WORD(a) harness_word(a)')
sub(W+'/pm/pixel_merge.h','#define BYTE(a) (*(volatile unsigned char *)(a))','#define BYTE(a) ((unsigned char)harness_word(a))')
sub(W+'/pm/pixel_merge.h','#define CALL(a,r,...) ((r (*)(__VA_ARGS__))(a))','#define CALL(a,r,...) ((r (*)(__VA_ARGS__))harness_call(a))')
sub(W+'/inc/card_read.h','#define Z72_CARD_CALL(a,r,...) ((r (*)(__VA_ARGS__))(a))','#define Z72_CARD_CALL(a,r,...) ((r (*)(__VA_ARGS__))harness_call(a))')
sub(W+'/nef_file.c','#define CALL(a,r,...) ((r (*)(__VA_ARGS__))(a))','#define CALL(a,r,...) ((r (*)(__VA_ARGS__))harness_call(a))')
PY
C="$E/plugins/pixel_merge/core"
cc -O2 -w -include "$W/harness.h" -I"$W/inc" -I"$E/sdk/core" -I"$E/sdk/abi" -I"$E/sdk" -I"$T/src" -I"$C" \
   "$W/harness.c" "$W/nef_file.c" "$C/ps_common.c" "$C/ps_align.c" "$C/ps_merge.c" "$C/ps_dng.c" "$C/ps_lens.c" \
   "$T/src/nef_io.c" -lm -o "$W/harness"
cc -O2 "$W/tailhash.c" -o "$W/tailhash"
"$W/harness" read "$FRAMES" "$NEF"
for alg in fast adaptive; do
  echo "camera  $alg x$FRAMES: $(HARNESS_HEADER_OUT="$W/camera_header.bin" "$W/harness" $alg "$FRAMES" "$NEF" 2>/dev/null | grep -E 'status|io:' | tr '\n' ' ')"
  [ -n "${HARNESS_HEADER_OUT:-}" ] && cp "$W/camera_header.bin" "$HARNESS_HEADER_OUT"
  if [ "${COMPARE:-0}" = 1 ]; then
    scale=1; [ "$FRAMES" -ge 16 ] && scale=2
    px=$((8256*5504*6*scale*scale))
    rm -f "$W/p.dng"; mkfifo "$W/p.dng"
    "$W/tailhash" "$px" "$W/desktop_header.bin" < "$W/p.dng" > "$W/hash.txt" &
    files=(); for _ in $(seq "$FRAMES"); do files+=("$NEF"); done
    "$T/build/z7ii-pixelshift" merge --files "${files[@]}" --algorithm $alg --scale $scale --output "$W/p.dng" --quiet
    wait
    echo "desktop $alg x$FRAMES: $(cat "$W/hash.txt")"
    python3 "$HERE/lens_tags.py" "$W/camera_header.bin" "$W/desktop_header.bin"
    rm -f "$W/p.dng"
  fi
done
