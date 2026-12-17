#!/usr/bin/env bash
# Render sim-loop on a low-RAM machine (~8 GB): bundle, render and cover each run in their own
# memory-capped systemd unit, so an OOM kills only that step (not the editor), and the bundler's
# memory never adds up with Chrome's. --collect unloads a failed unit, so the script can simply be re-run.
#
#   bash examples/sim-loop/render.sh
#
# -> renders/sim-loop/sim-loop.mp4 (voice + drone + SFX, -14 LUFS / -1 dBTP, faststart), cover.png
set -euo pipefail
cd "$(dirname "$0")/../.."
ID=sim-loop
OUT=renders/$ID
# on disk, not /tmp: /tmp is RAM here, and the bundle carries a full copy of public/
BUNDLE=renders/.bundle-$ID
mkdir -p "$OUT"
rm -rf "$BUNDLE"

step() {
  local name=$1; shift
  echo "== $name"
  systemd-run --user --pipe --wait --collect --quiet --unit="cue-$ID-$name-$$" \
    -p MemoryMax=2900M -p MemorySwapMax=0 -p OOMScoreAdjust=900 \
    --working-directory="$PWD" -E PATH="$PATH" -E HOME="$HOME" "$@"
}

step bundle npx remotion bundle examples/index.ts --out-dir "$BUNDLE" --public-dir public --log=error
step render npx remotion render "$BUNDLE" $ID "$OUT/$ID.raw.mp4" --concurrency=1
step cover npx remotion still "$BUNDLE" $ID "$OUT/cover.png" --frame=940 --log=error
rm -r "$BUNDLE"

echo "== loudness"
TARGET='I=-14:TP=-1:LRA=11'
JSON=$(ffmpeg -hide_banner -i "$OUT/$ID.raw.mp4" -af "loudnorm=$TARGET:print_format=json" -f null - 2>&1 | sed -n '/^{/,/^}/p')
m() { python3 -c "import json,sys; print(json.loads(sys.argv[1])[sys.argv[2]])" "$JSON" "$1"; }
ffmpeg -hide_banner -v error -y -i "$OUT/$ID.raw.mp4" -c:v copy \
  -af "loudnorm=$TARGET:measured_I=$(m input_i):measured_TP=$(m input_tp):measured_LRA=$(m input_lra):measured_thresh=$(m input_thresh):offset=$(m target_offset):linear=true,alimiter=limit=0.85:level=false" \
  -ar 48000 -c:a aac -b:a 192k -movflags +faststart "$OUT/$ID.mp4"
rm "$OUT/$ID.raw.mp4"
echo "done -> $OUT/$ID.mp4"
