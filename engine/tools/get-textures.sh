#!/usr/bin/env bash
# Download the CC0 ambientCG texture sets the example scenes use into assets/library/ambientcg/ (credited in
# assets/credits.json). Scenes still render without them, just untextured.   engine/tools/get-textures.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
for id in Asphalt031 PavingStones081 Concrete034 Grass004 CorrugatedSteel007A Rust009 Wood049 Bark014 Metal009; do
  [ -d "assets/library/ambientcg/$id" ] && { echo "have $id"; continue; }
  node scripts/web-asset.mjs get ambientcg "$id"
done
