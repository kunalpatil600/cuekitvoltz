#!/usr/bin/env bash
# Build (if needed) and run a neon scene in a memory-capped unit, then convert the frames.
#   engine/run.sh <scene> <out-dir> [neon args...] [--png] [--mp4]
#   engine/run.sh cyber_car renders/cyber-car/still --frames 60 --spp 128 --png
#   engine/run.sh cyber_car renders/cyber-car/shot --frames 0:191 --spp 64 --mp4
#   --ss: render at 2x --w/--h and lanczos-downscale the PNGs (smooth edges + far less speckle; ~2.5x the time)
set -euo pipefail
cd "$(dirname "$0")/.."
scene=$1; out=$2; shift 2
png=0; mp4=0; ss=0; args=()
for a in "$@"; do
  case $a in --png) png=1 ;; --mp4) mp4=1 ;; --ss) ss=1; png=1 ;; *) args+=("$a") ;; esac
done
if [ $ss = 1 ]; then   # double the size flags
  for i in "${!args[@]}"; do case ${args[$i]} in --w|--h) args[$((i+1))]=$(( ${args[$((i+1))]} * 2 )) ;; esac; done
fi
if [ ! -d engine/build ]; then
  cxx=${NEON_CXX:-$(command -v g++-15 || command -v g++)}   # CUDA 13 needs GCC <= 15 as host compiler
  cmake -S engine -B engine/build -G Ninja -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_CUDA_HOST_COMPILER="$cxx" ${NEON_CMAKE_ARGS:-} >/dev/null
fi
cmake --build engine/build >/dev/null
status=$(cat /sys/class/power_supply/BAT*/status 2>/dev/null | head -1); status=${status:-Unknown}
[ "$status" = Discharging ] && echo "[run] on battery: the GPU is power-capped, expect ~5x slower frames"
mkdir -p "$out"
systemd-run --user --unit="cue-neon-$scene-$$" --wait --collect -q -p MemoryMax=2900M -p MemorySwapMax=0 -p OOMScoreAdjust=900 \
  --working-directory="$PWD" -E PATH="$PATH" -E HOME="$HOME" $(env | grep -o '^NEON_[A-Z_]*' | sed 's/^/-E /') \
  bash -c "engine/build/neon-$scene --out '$out' ${args[*]:-} > '$out/log.txt' 2>&1" || { tr '\r' '\n' < "$out/log.txt" | tail -5; exit 1; }
tr '\r' '\n' < "$out/log.txt" | grep -v '^  sample' | tail -3
if [ $png = 1 ]; then
  vf=""; [ $ss = 1 ] && vf="-vf scale=iw/2:ih/2:flags=lanczos"
  for f in "$out"/*.ppm; do ffmpeg -loglevel error -y -i "$f" $vf "${f%.ppm}.png"; done; echo "[run] png -> $out"
fi
if [ $mp4 = 1 ]; then
  ffmpeg -loglevel error -y -framerate 24 -pattern_type glob -i "$out/*.ppm" -vf "pad=1920:1080:(ow-iw)/2:(oh-ih)/2" \
    -c:v libx264 -crf 16 -pix_fmt yuv420p -movflags +faststart "$out/shot.mp4" && echo "[run] mp4 -> $out/shot.mp4"
fi
